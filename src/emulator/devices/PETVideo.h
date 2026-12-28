#pragma once

#include "emulator/core/IBusDevice.h"
#include "emulator/core/IHasPanel.h"
#include <array>
#include <cstdint>
#include <functional>
#include <string>

class Memory;
class ROM;

// ---------------------------------------------------------------------------
// PETVideo — the discrete-logic 40x25 monochrome display of the 40-column
// Commodore PET. Screen memory is $8000; bit 7 of a character inverts it; VIA
// CA2 picks the graphics or the lower-case half of the character ROM. The
// vertical retrace clocks the 60 Hz interrupt.
// ---------------------------------------------------------------------------
class PETVideo : public IBusDevice, public IHasPanel {
public:
    static constexpr int BORDER = 20;
    static constexpr int WIDTH  = 320 + 2 * BORDER;
    static constexpr int HEIGHT = 200 + 2 * BORDER;

    const char* deviceName() const override { return "PET video"; }
    void        reset() override { cycle_ = 0; lowerCase_ = false; render(); }
    void        clock() override {
        ++cycle_;
        if (cycle_ == kVisible) { render(); if (onRetrace) onRetrace(false); }
        if (cycle_ >= kFrame)   { cycle_ = 0; if (onRetrace) onRetrace(true); }
    }
    uint8_t     read (uint16_t) const override { return 0xFF; }
    void        write(uint16_t, uint8_t) override {}
    std::string statusLine() const override { return lowerCase_ ? "40x25 lower case" : "40x25 graphics"; }
    void        drawPanelContent() override;

    void connectMemory(const Memory* ram, const ROM* chars) { ram_ = ram; chars_ = chars; }
    void setLowerCase(bool on) { lowerCase_ = on; }
    bool inRetrace() const { return cycle_ >= kVisible; }
    const uint8_t* framebuffer() const { return fb_.data(); }

    std::function<void(bool)> onRetrace;    // false = retrace begins

private:
    static constexpr int kFrame   = 16667;
    static constexpr int kVisible = 12800;  // 200 lines of 64 cycles
    void render();

    std::array<uint8_t, WIDTH * HEIGHT * 4> fb_{};
    const Memory* ram_   = nullptr;
    const ROM*    chars_ = nullptr;
    int  cycle_ = 0;
    bool lowerCase_ = false;
};
