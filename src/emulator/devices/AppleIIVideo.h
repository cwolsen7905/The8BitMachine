#pragma once

#include "emulator/core/IBusDevice.h"
#include "emulator/core/IHasPanel.h"
#include <array>
#include <cstdint>
#include <string>

class AppleIIIO;
class AppleIIMemory;

// ---------------------------------------------------------------------------
// AppleIIVideo — Apple II+ / IIe display
//
//   text     40x24, or 80x24 on the IIe
//   lo-res   40x48 blocks in 16 colours
//   hi-res   280x192 with the colours an NTSC monitor makes of the pixels
//   mixed    graphics above four lines of text
//
// Drawn one scan line at a time, 65 cycles each, 262 lines a frame. The
// framebuffer is 560 dots wide so 80-column text is sharp; each dot is half
// as wide as it is tall.
// ---------------------------------------------------------------------------
class AppleIIVideo : public IBusDevice, public IHasPanel {
public:
    static constexpr int   WIDTH  = 560;
    static constexpr int   HEIGHT = 192;
    static constexpr float PIXEL_ASPECT = 0.5f;

    enum class Monitor { Colour, Green, Amber };

    AppleIIVideo() { fb_.fill(0); }

    const char* deviceName() const override { return "Apple II video"; }
    void    reset()                 override;
    void    clock()                 override;
    uint8_t read (uint16_t) const   override { return 0xFF; }
    void    write(uint16_t, uint8_t) override {}
    std::string statusLine() const  override;
    void drawPanelContent() override;

    void connect(AppleIIIO* io, const AppleIIMemory* mem) { io_ = io; mem_ = mem; }
    void setMonitor(Monitor m) { monitor_ = m; }

    const uint8_t* framebuffer() const { return fb_.data(); }

private:
    AppleIIIO*           io_  = nullptr;
    const AppleIIMemory* mem_ = nullptr;
    std::array<uint8_t, WIDTH * HEIGHT * 4> fb_{};
    Monitor monitor_ = Monitor::Colour;

    int cycle_ = 0;
    int line_  = 0;
    int frame_ = 0;

    void drawLine(int y);
    void drawText (int y, bool col80);
    void drawLoRes(int y);
    void drawHiRes(int y);
    void dot(int x, int y, int colour);     // 0-15, lo-res palette
    uint8_t glyphRow(uint8_t ch, int row, bool& invert) const;

    static const uint8_t kFont[128][8];     // 7 pixels a row, bit 6 leftmost
};
