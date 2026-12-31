#pragma once

#include "emulator/core/IBusDevice.h"
#include "emulator/core/IHasPanel.h"
#include <cstdint>
#include <string>

// ---------------------------------------------------------------------------
// AppleIISwitches — every soft switch on the machine. AppleIIIO owns and
// changes them; the memory map and the video read them.
// ---------------------------------------------------------------------------
struct AppleIISwitches {
    // Video
    bool text = true, mixed = false, page2 = false, hires = false;
    // IIe memory and video
    bool store80 = false, ramRd = false, ramWrt = false, intCxRom = false;
    bool altZp = false, slotC3Rom = false, col80 = false, altChar = false;
    // Language card
    bool lcReadRam = false, lcWrite = false, lcBank2 = true, lcPreWrite = false;
};

// ---------------------------------------------------------------------------
// AppleIIIO — the $C000-$C0FF I/O page of an Apple II+ or IIe
//
//   $C000        keyboard data (bit 7 = a key is waiting)
//   $C000-$C00F  (write, IIe) memory and 80-column switches
//   $C010        clear the keyboard strobe
//   $C011-$C01F  (IIe) read back the switches
//   $C030        speaker: each access moves the cone
//   $C050-$C057  graphics / text, mixed, page, lo-res / hi-res
//   $C061-$C063  buttons (Open Apple, Closed Apple on the IIe)
//   $C064-$C067  paddles, timed from an access to $C070
//   $C080-$C08F  language card banking
// ---------------------------------------------------------------------------
class AppleIIIO : public IBusDevice, public IHasPanel {
public:
    const char* deviceName() const override { return "Apple II I/O"; }
    void    reset()                          override;
    void    clock()                          override { ++cycles_; }
    uint8_t read (uint16_t off) const        override;
    uint8_t peek (uint16_t off) const        override;
    void    write(uint16_t off, uint8_t val) override;
    std::string statusLine() const           override;
    void drawPanelContent() override;

    // The II+ has no lower case, no aux memory and no switch read-back.
    void setModelIIe(bool iie) { iie_ = iie; }
    bool isIIe() const         { return iie_; }

    void pressKey(uint8_t ascii);
    void setKeyDown(bool down)            { keyDown_ = down; }
    void setButton(int n, bool down)      { if (n >= 0 && n < 3) button_[n] = down; }
    void setPaddle(int n, uint8_t v)      { if (n >= 0 && n < 4) paddle_[n] = v; }

    const AppleIISwitches& switches() const { return sw_; }
    float audio() const { return speaker_ ? 0.4f : -0.4f; }

    // Scanner position, supplied by the video for the IIe's $C019.
    void setVBlank(bool v) { vblank_ = v; }

private:
    void access(uint16_t off, bool isWrite);

    AppleIISwitches sw_;
    bool     iie_     = true;
    uint8_t  key_     = 0;
    bool     keyDown_ = false;
    bool     button_[3] = {};
    uint8_t  paddle_[4] = { 127, 127, 127, 127 };
    bool     speaker_ = false;
    bool     vblank_  = false;
    uint64_t cycles_  = 0;
    uint64_t paddleT0_ = 0;
};
