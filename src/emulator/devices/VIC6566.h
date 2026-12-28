#pragma once

#include "emulator/core/IBusDevice.h"
#include "emulator/core/IHasPanel.h"
#include <array>
#include <cstdint>
#include <string>

class Bus;
class Memory;
class ROM;

// ---------------------------------------------------------------------------
// VIC6566 — MOS 6567 (NTSC) Video Interface Controller, "VIC-II".
//
// Draws eight pixels per clock, so a program that changes a colour, the
// scroll or the mode part-way down the screen gets the split it asked for.
//
//   - all five display modes: text, multicolour text, extended colour text,
//     hires bitmap and multicolour bitmap
//   - eight sprites with multicolour, expansion, priority and both collision
//     registers
//   - bad lines, which stop the CPU for the 40 cycles the chip needs the bus
//   - open/closed borders (RSEL, CSEL, DEN) and fine scrolling
//   - raster, sprite-sprite and sprite-background interrupts
//
// Memory: on a C64 the chip sees one of four 16 KB banks of RAM, chosen by
// CIA2, with the character ROM overlaid at $1000 in banks 0 and 2. On a
// custom machine with no character ROM it reads through the bus and uses the
// embedded open font at $1000.
// ---------------------------------------------------------------------------
class VIC6566 : public IBusDevice, public IHasPanel {
public:
    // Visible picture: the 320x200 window plus border.
    static constexpr int BORDER_X = 32;
    static constexpr int BORDER_Y = 20;
    static constexpr int ACTIVE_W = 320;
    static constexpr int ACTIVE_H = 200;
    static constexpr int WIDTH    = ACTIVE_W + 2 * BORDER_X;  // 384
    static constexpr int HEIGHT   = ACTIVE_H + 2 * BORDER_Y;  // 240

    VIC6566();

    // IBusDevice
    const char* deviceName() const override { return "VIC-II"; }
    void        reset()            override;
    void        clock()            override;
    uint8_t     read (uint16_t off) const override;
    uint8_t     peek (uint16_t off) const override;
    void        write(uint16_t off, uint8_t val) override;
    std::string statusLine() const override;

    // IHasPanel
    void drawPanelContent() override;

    // Video memory. charRom may be null (embedded font); with ram null the
    // chip reads through the bus.
    void connectBus(Bus* b) { bus_ = b; }
    void connectMemory(Memory* ram, const ROM* charRom) { ram_ = ram; charRom_ = charRom; }
    void setBank(uint8_t bank) { bank_ = bank & 3; }
    uint8_t bank() const { return bank_; }

    // Colour RAM — 1 KB at $D800, four bits per cell.
    uint8_t readColorRam (uint16_t offset) const { return colorRAM_[offset & 0x3FF] | 0xF0; }
    void    writeColorRam(uint16_t offset, uint8_t val) { colorRAM_[offset & 0x3FF] = val & 0x0F; }

    const uint8_t* framebuffer() const { return fb_.data(); }
    bool frameDirty() const { return dirty_; }
    void clearDirty()       { dirty_ = false; }

    // Interrupt output (level).
    bool irqAsserted() const { return (reg_[REG_ISR] & reg_[REG_IEN] & 0x0F) != 0; }

    // True while the chip has taken the bus from the CPU (bad line).
    bool cpuStalled() const { return badLine_ && rasterX_ >= kFetchFirst && rasterX_ <= kFetchLast; }

    static constexpr uint8_t REG_CR1   = 0x11;
    static constexpr uint8_t REG_RSTR  = 0x12;
    static constexpr uint8_t REG_SPREN = 0x15;
    static constexpr uint8_t REG_CR2   = 0x16;
    static constexpr uint8_t REG_YEXP  = 0x17;
    static constexpr uint8_t REG_MPTR  = 0x18;
    static constexpr uint8_t REG_ISR   = 0x19;
    static constexpr uint8_t REG_IEN   = 0x1A;
    static constexpr uint8_t REG_SPRPR = 0x1B;
    static constexpr uint8_t REG_SPRMC = 0x1C;
    static constexpr uint8_t REG_XEXP  = 0x1D;
    static constexpr uint8_t REG_M2M   = 0x1E;
    static constexpr uint8_t REG_M2D   = 0x1F;
    static constexpr uint8_t REG_BORDC = 0x20;
    static constexpr uint8_t REG_BG0   = 0x21;
    static constexpr uint8_t REG_BG1   = 0x22;
    static constexpr uint8_t REG_BG2   = 0x23;
    static constexpr uint8_t REG_BG3   = 0x24;

private:
    static constexpr int CYCLES_PER_LINE = 65;
    static constexpr int LINES_PER_FRAME = 263;
    static constexpr int kFirstLine  = 51 - BORDER_Y;      // raster line of picture row 0
    static constexpr int kFetchFirst = 12;
    static constexpr int kFetchLast  = 54;
    // The CPU core runs a whole instruction on its first cycle, about three
    // cycles before the real chip would do the store. Drawing three cycles
    // early keeps mid-line register changes at the right pixel.
    static constexpr int kDrawFirst  = 8;
    static constexpr int kDrawLast   = kDrawFirst + WIDTH / 8 - 1;

    struct Color { uint8_t r, g, b; };
    static const Color kPalette[16];

    struct Sprite {
        bool    active = false;
        bool    yHold  = false;      // second line of a Y-expanded row
        int     row    = 0;
        uint32_t data  = 0;          // 24 pixels for the current line
    };

    mutable uint8_t reg_[64] = {};   // mutable: collision registers clear on read
    uint16_t rasterCompare() const { return uint16_t(reg_[REG_RSTR] | ((reg_[REG_CR1] & 0x80) << 1)); }

    uint8_t vread(uint16_t addr) const;       // addr within the 16 KB bank
    void raise(uint8_t bit) { reg_[REG_ISR] |= bit; }
    void startLine();
    void endLine();
    void checkBadLine();
    void prepareSprites();
    void drawBlock(int block);
    void setPixel(int x, int y, uint8_t colour);

    std::array<uint8_t, WIDTH * HEIGHT * 4> fb_{};
    uint8_t colorRAM_[1024] = {};

    Bus*       bus_     = nullptr;
    Memory*    ram_     = nullptr;
    const ROM* charRom_ = nullptr;
    uint8_t    bank_    = 0;

    int  rasterX_ = 0;
    int  rasterY_ = 0;
    bool dirty_   = false;

    // Sequencer
    bool denLatch_ = false;    // DEN was seen on line $30
    bool badLine_  = false;
    bool display_  = false;    // display state vs idle state
    int  vcBase_   = 0;
    int  rc_       = 0;
    uint8_t matrix_[40] = {};
    uint8_t colour_[40] = {};
    uint8_t gfx_[41]    = {};  // graphics byte per column on this line
    bool vBorder_ = true;
    bool mBorder_ = true;

    // Sprites, merged into one line buffer before the line is drawn
    Sprite  spr_[8];
    bool    anySprite_ = false;
    uint8_t sprMask_ [WIDTH] = {};
    uint8_t sprColor_[WIDTH] = {};
    bool    sprBehind_[WIDTH] = {};
};
