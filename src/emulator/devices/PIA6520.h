#pragma once

#include "emulator/core/IBusDevice.h"
#include "emulator/core/IHasPanel.h"
#include <cstdint>
#include <functional>
#include <string>

// ---------------------------------------------------------------------------
// PIA6520 — MOS 6520 Peripheral Interface Adapter: two 8-bit ports, each with
// an interrupt input (C1) and a second control line (C2). The PET uses two.
// ---------------------------------------------------------------------------
class PIA6520 : public IBusDevice, public IHasPanel {
public:
    explicit PIA6520(std::string name = "MOS 6520 PIA") : name_(std::move(name)) {}

    const char* deviceName() const override { return name_.c_str(); }
    void reset() override { for (auto& p : port_) p = Port{}; }
    uint8_t read(uint16_t off) const override {
        const uint8_t v = peek(off);
        const Port& p = port_[(off >> 1) & 1];
        if (!(off & 1) && (p.cr & 0x04)) p.flags = 0;     // reading data acknowledges
        return v;
    }
    uint8_t peek(uint16_t off) const override;
    void write(uint16_t off, uint8_t v) override;
    std::string statusLine() const override;
    void drawPanelContent() override;

    bool irqAsserted() const { return port_[0].irq() || port_[1].irq(); }
    void setC1(int port, bool level) {
        Port& p = port_[port];
        if (level != p.c1 && level == ((p.cr & 0x02) != 0)) p.flags |= 0x80;
        p.c1 = level;
    }
    uint8_t pins(int port) const { return uint8_t(port_[port].out | ~port_[port].ddr); }

    std::function<uint8_t()> readA, readB;   // outside pin levels

private:
    struct Port {
        uint8_t out = 0, ddr = 0, cr = 0;
        mutable uint8_t flags = 0;
        bool c1 = true;
        bool irq() const { return (flags & 0x80) && (cr & 0x01); }
    };
    std::string name_;
    Port port_[2];
};
