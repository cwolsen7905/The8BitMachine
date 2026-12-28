#pragma once

#include "emulator/core/IBusDevice.h"
#include "emulator/core/IHasPanel.h"
#include <array>
#include <cstdint>
#include <string>

class Memory;
class ROM;

// ---------------------------------------------------------------------------
// VIC6560 — MOS 6560 (NTSC) Video Interface Chip: the VIC-20's picture and
// its sound.
//
// Video: a movable, resizable character window (22x23 at power-on), 8x8 or
// 8x16 characters, hires or multicolour per cell, 16 background and 8 border
// colours. Drawn a line at a time, so raster splits work per line.
// Sound: three square-wave voices an octave apart, noise, one volume.
//
// The chip has a 14-bit bus of its own: its $0000-$1FFF is the CPU's
// $8000-$9FFF (character ROM), its $2000-$3FFF is CPU $0000-$1FFF.
// ---------------------------------------------------------------------------
class VIC6560 : public IBusDevice, public IHasPanel {
public:
    static constexpr int WIDTH  = 224;
    static constexpr int HEIGHT = 232;
    static constexpr float PIXEL_ASPECT = 1.5f;   // pixels are half again as wide as tall

    const char* deviceName() const override { return "VIC 6560"; }
    void        reset() override;
    void        clock() override;
    uint8_t     read (uint16_t off) const override;
    void        write(uint16_t off, uint8_t v) override { reg_[off & 15] = v; }
    std::string statusLine() const override;
    void        drawPanelContent() override;

    void connectMemory(const Memory* ram, const ROM* chars) { ram_ = ram; chars_ = chars; }

    const uint8_t* framebuffer() const { return fb_.data(); }

    // Speaker level for this cycle, -1..1.
    float audio() const { return audio_; }

private:
    static constexpr int kCyclesPerLine = 65;
    static constexpr int kLinesPerFrame = 261;
    static constexpr int kFirstLine = 26;      // raster line of picture row 0
    static const uint8_t kPalette[16][3];

    uint8_t vread(uint16_t addr) const;
    void drawLine();
    void clockSound();

    std::array<uint8_t, WIDTH * HEIGHT * 4> fb_{};
    const Memory* ram_   = nullptr;
    const ROM*    chars_ = nullptr;
    uint8_t reg_[16] = {};
    int cycle_ = 0, line_ = 0;
    int textRow_ = 0, textLine_ = 0;           // position inside the character window
    int prescale_ = 0;
    int counter_[4] = {};
    bool square_[4] = {};
    uint16_t lfsr_ = 0xFFFF;
    float audio_ = 0.0f;
};
