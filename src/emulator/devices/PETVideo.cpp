#include "emulator/devices/PETVideo.h"
#include "emulator/devices/Memory.h"
#include "emulator/devices/ROM.h"
#include <imgui.h>

void PETVideo::render() {
    for (int i = 0; i < WIDTH * HEIGHT; ++i) {
        uint8_t* p = &fb_[i * 4];
        p[0] = 0x04; p[1] = 0x10; p[2] = 0x08; p[3] = 0xFF;
    }
    if (!ram_ || !chars_) return;
    for (int row = 0; row < 25; ++row)
        for (int col = 0; col < 40; ++col) {
            const uint8_t ch = ram_->read(uint16_t(0x8000 + row * 40 + col));
            for (int y = 0; y < 8; ++y) {
                uint8_t bits = chars_->read(uint16_t((lowerCase_ ? 0x400 : 0) + (ch & 0x7F) * 8 + y));
                if (ch & 0x80) bits = uint8_t(~bits);
                for (int x = 0; x < 8; ++x) {
                    if (!((bits >> (7 - x)) & 1)) continue;
                    uint8_t* p = &fb_[((BORDER + row * 8 + y) * WIDTH + BORDER + col * 8 + x) * 4];
                    p[0] = 0x55; p[1] = 0xFF; p[2] = 0x88;
                }
            }
        }
}

void PETVideo::drawPanelContent() {
    ImGui::Text("Screen    $8000-$83E7");
    ImGui::Text("Characters  %s", lowerCase_ ? "lower case" : "graphics");
    ImGui::Text("Frame cycle %d %s", cycle_, inRetrace() ? "(retrace)" : "");
}
