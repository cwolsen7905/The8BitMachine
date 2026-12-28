#pragma once

#include "emulator/core/IBusDevice.h"
#include "emulator/core/IHasPanel.h"
#include <cstdint>
#include <functional>
#include <string>

// ---------------------------------------------------------------------------
// VIA6522 — MOS 6522 Versatile Interface Adapter.
//
// Two 8-bit ports, two 16-bit timers, a shift register and four control
// lines. Used by the VIC-20 (two of them) and the PET (one).
//
// Port inputs come from readA / readB, which return the level of each pin as
// driven from outside; undriven pins read high. The shift register supports
// the free-running mode (ACR mode 4) that PET programs use to make sound.
// ---------------------------------------------------------------------------
class VIA6522 : public IBusDevice, public IHasPanel {
public:
    explicit VIA6522(std::string name = "MOS 6522 VIA") : name_(std::move(name)) { reset(); }

    const char* deviceName() const override { return name_.c_str(); }
    void        reset() override;
    void        clock() override;
    uint8_t     read (uint16_t off) const override;
    uint8_t     peek (uint16_t off) const override;
    void        write(uint16_t off, uint8_t v) override;
    std::string statusLine() const override;
    void        drawPanelContent() override;

    bool irqAsserted() const { return (ifr_ & ier_ & 0x7F) != 0; }

    // Pin levels driven by this chip (inputs float high).
    uint8_t portAPins() const { return uint8_t(ora_ | ~ddra_); }
    uint8_t portBPins() const { return uint8_t(orb_ | ~ddrb_); }
    bool ca2() const { return ca2_; }
    bool cb2() const { return srFreeRun() ? srOut_ : cb2_; }
    bool srFreeRun() const { return ((acr_ >> 2) & 7) == 4; }

    // External edges on the control inputs.
    void setCA1(bool level) { edge(ca1_, level, pcr_ & 0x01, 0x02); }
    void setCB1(bool level) { edge(cb1_, level, pcr_ & 0x10, 0x10); }

    std::function<uint8_t()> readA, readB;   // outside pin levels
    std::function<void()>    onOutput;       // ports, CA2 or CB2 changed

private:
    void edge(bool& state, bool level, bool rising, uint8_t flag) {
        if (level != state && level == rising) ifr_ |= flag;
        state = level;
    }
    void applyPCR();
    void changed() { if (onOutput) onOutput(); }

    std::string name_;
    uint8_t ora_ = 0, orb_ = 0, ddra_ = 0, ddrb_ = 0;
    uint16_t t1_ = 0xFFFF, t1Latch_ = 0xFFFF, t2_ = 0xFFFF;
    uint8_t t2LatchLo_ = 0xFF;
    bool t1Armed_ = false, t2Armed_ = false, t1Reload_ = false;
    uint8_t sr_ = 0, acr_ = 0, pcr_ = 0, ier_ = 0;
    mutable uint8_t ifr_ = 0;
    bool ca1_ = true, cb1_ = true, ca2_ = true, cb2_ = true;
    int  srTimer_ = 0;
    bool srOut_ = false;
};
