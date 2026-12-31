#include "emulator/devices/VIC6560.h"
#include "emulator/devices/Memory.h"
#include "emulator/devices/ROM.h"
#include "gui/ui/Widgets.h"
#include <imgui.h>
#include <cstdio>
#include <cstring>

const uint8_t VIC6560::kPalette[16][3] = {
    {0x00,0x00,0x00}, {0xFF,0xFF,0xFF}, {0xB6,0x1F,0x21}, {0x4D,0xF0,0xFF},
    {0xB4,0x3F,0xFF}, {0x44,0xE2,0x37}, {0x1A,0x34,0xFF}, {0xDC,0xD7,0x1B},
    {0xCA,0x54,0x00}, {0xE9,0xB0,0x72}, {0xE7,0x92,0x93}, {0x9A,0xF7,0xFD},
    {0xE0,0x9F,0xFF}, {0x8F,0xE4,0x93}, {0x82,0x90,0xFF}, {0xE5,0xDE,0x85},
};

void VIC6560::reset() {
    std::memset(reg_, 0, sizeof reg_);
    cycle_ = line_ = textRow_ = textLine_ = 0;
    prescale_ = 0;
    for (int i = 0; i < 4; ++i) { counter_[i] = 0; square_[i] = false; }
    lfsr_ = 0xFFFF;
    audio_ = 0.0f;
    for (size_t i = 0; i < fb_.size(); ++i) fb_[i] = (i & 3) == 3 ? 0xFF : 0;
}

uint8_t VIC6560::vread(uint16_t a) const {
    a &= 0x3FFF;
    if (a & 0x2000) return ram_ ? ram_->read(a & 0x1FFF) : 0xFF;
    if (a < 0x1000) return chars_ ? chars_->read(a) : 0xFF;
    if (a >= 0x1400 && a < 0x1800 && ram_) return ram_->read(uint16_t(0x8000 | a));  // colour RAM
    return 0xFF;
}

void VIC6560::clock() {
    clockSound();
    if (++cycle_ < kCyclesPerLine) return;
    cycle_ = 0;
    drawLine();
    if (++line_ >= kLinesPerFrame) line_ = 0;
}

void VIC6560::drawLine() {
    if (line_ == 0) { textRow_ = textLine_ = 0; }

    const int  cols   = reg_[2] & 0x7F;
    const int  rows   = (reg_[3] >> 1) & 0x3F;
    const int  charH  = (reg_[3] & 1) ? 16 : 8;
    const int  top    = reg_[1] * 2;
    const int  left   = (reg_[0] & 0x7F) * 4 + 4;
    const uint8_t border = reg_[15] & 7;
    const uint8_t bg     = reg_[15] >> 4;
    const bool    normal = reg_[15] & 8;
    const uint8_t aux    = reg_[14] >> 4;

    const bool inText = line_ >= top && textRow_ < rows;
    const int  y      = line_ - kFirstLine;
    uint8_t* row = (y >= 0 && y < HEIGHT) ? fb_.data() + y * WIDTH * 4 : nullptr;

    auto put = [&](int x, uint8_t c) {
        if (x < 0 || x >= WIDTH) return;
        uint8_t* p = row + x * 4;
        p[0] = kPalette[c][0]; p[1] = kPalette[c][1]; p[2] = kPalette[c][2]; p[3] = 0xFF;
    };
    if (row) {
        for (int x = 0; x < WIDTH; ++x) put(x, border);
        if (inText) {
            const uint16_t screen = uint16_t(((reg_[5] & 0xF0) << 6) | ((reg_[2] & 0x80) << 2));
            const uint16_t chars  = uint16_t((reg_[5] & 0x0F) << 10);
            const uint16_t colour = uint16_t(0x9400 | ((reg_[2] & 0x80) << 2));
            for (int c = 0; c < cols; ++c) {
                const int     cell = textRow_ * cols + c;
                const uint8_t ch   = vread(uint16_t(screen + cell));
                const uint8_t cc   = ram_ ? ram_->read(uint16_t(colour + (cell & 0x1FF))) & 0x0F : 0;
                const uint8_t bits = vread(uint16_t(chars + ch * charH + textLine_));
                for (int i = 0; i < 8; ++i) {
                    uint8_t px;
                    if (cc & 8) {
                        const int two = (bits >> (6 - (i & ~1))) & 3;
                        px = two == 0 ? bg : two == 1 ? border : two == 2 ? (cc & 7) : aux;
                    } else {
                        const bool one = (bits >> (7 - i)) & 1;
                        px = one == normal ? (cc & 7) : bg;
                    }
                    put(left + c * 8 + i, px);
                }
            }
        }
    }
    if (inText && ++textLine_ >= charH) { textLine_ = 0; ++textRow_; }
}

// Each voice divides the clock by a different power of two, then by
// (255 - value); the output flips each time its counter runs out.
void VIC6560::clockSound() {
    prescale_ = (prescale_ + 1) & 0xFF;
    static constexpr int kMask[4] = { 0x7F, 0x3F, 0x1F, 0x0F };   // bass, alto, soprano, noise
    bool step = false;
    for (int v = 0; v < 4; ++v) {
        if (prescale_ & kMask[v]) continue;
        step = true;
        const uint8_t r = reg_[10 + v];
        if (++counter_[v] < 128 - (r & 0x7F)) continue;
        counter_[v] = 0;
        if (v < 3) {
            square_[v] = !square_[v];
        } else {
            const int bit = ((lfsr_ >> 15) ^ (lfsr_ >> 14) ^ (lfsr_ >> 12) ^ (lfsr_ >> 3)) & 1;
            lfsr_ = uint16_t(lfsr_ << 1 | bit);
            square_[3] = lfsr_ & 1;
        }
    }
    if (!step) return;
    float sum = 0.0f;
    for (int v = 0; v < 4; ++v)
        if (reg_[10 + v] & 0x80) sum += square_[v] ? 0.25f : -0.25f;
    audio_ = sum * float(reg_[14] & 0x0F) / 15.0f;
}

uint8_t VIC6560::read(uint16_t off) const {
    switch (off & 15) {
        case 3:  return uint8_t((reg_[3] & 0x7F) | ((line_ & 1) << 7));
        case 4:  return uint8_t(line_ >> 1);
        case 6: case 7: return 0x00;          // light pen
        case 8: case 9: return 0xFF;          // paddles
        default: return reg_[off & 15];
    }
}

std::string VIC6560::statusLine() const {
    char b[64];
    std::snprintf(b, sizeof b, "Raster:$%03X  %dx%d", line_, reg_[2] & 0x7F, (reg_[3] >> 1) & 0x3F);
    return b;
}

void VIC6560::drawPanelContent() {
    auto swatch = [](const char* id, uint8_t c) {
        ImGui::ColorButton(id, ImVec4(kPalette[c][0] / 255.0f, kPalette[c][1] / 255.0f, kPalette[c][2] / 255.0f, 1.0f),
            ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoBorder, ImVec2(14, 14));
    };
    if (ImGui::CollapsingHeader("Picture", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Text("Raster $%03X   Window %d x %d at %d, %d", line_, reg_[2] & 0x7F,
                    (reg_[3] >> 1) & 0x3F, reg_[0] & 0x7F, reg_[1]);
        ImGui::Text("Screen "); ImGui::SameLine(); swatch("##bg", reg_[15] >> 4);
        ImGui::SameLine(0, 16); ImGui::Text("Border "); ImGui::SameLine(); swatch("##bd", reg_[15] & 7);
        ImGui::SameLine(0, 16); ImGui::Text("Aux "); ImGui::SameLine(); swatch("##ax", reg_[14] >> 4);
    }
    if (ImGui::CollapsingHeader("Sound", ImGuiTreeNodeFlags_DefaultOpen)) {
        static const char* const kNames[4] = { "Bass", "Alto", "Soprano", "Noise" };
        for (int v = 0; v < 4; ++v) {
            const uint8_t r = reg_[10 + v];
            if (r & 0x80) ImGui::Text("%-8s $%02X  %.0f Hz", kNames[v], r, 1022727.0 / (256 >> v) / (128 - (r & 0x7F)));
            else          ImGui::TextDisabled("%-8s $%02X  off", kNames[v], r);
        }
        ImGui::Text("Volume   %d", reg_[14] & 0x0F);
    }
}
