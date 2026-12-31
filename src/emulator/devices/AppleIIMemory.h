#pragma once

#include "emulator/core/IBusDevice.h"
#include "emulator/devices/AppleIIIO.h"
#include "emulator/devices/Memory.h"
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// AppleIIMemory — everything an Apple II sees outside the I/O page: main RAM,
// the IIe's 64 KB of auxiliary RAM, the language card, and the ROMs.
//
// Mapped over $0000-$FFFF behind the I/O page. Which memory answers depends
// on the soft switches owned by AppleIIIO.
// ---------------------------------------------------------------------------
class AppleIIMemory : public IBusDevice {
public:
    AppleIIMemory(Memory& ram, const AppleIISwitches& sw) : main_(ram), sw_(sw) {}

    const char* deviceName() const override { return "Apple II memory"; }
    std::string statusLine() const override {
        return std::string(iie_ ? "128 KB" : "64 KB") + (sw_.lcReadRam ? "  RAM at $D000" : "  ROM at $D000");
    }
    void    reset() override { aux_.fill(0); }
    uint8_t read (uint16_t a) const override;
    void    write(uint16_t a, uint8_t v) override;

    // Split a ROM file into its parts by size. Returns an error, or "".
    //   12 KB         $D000-$FFFF                                (II, II+)
    //   16 KB         $C000-$FFFF                                (IIe)
    //   20 KB         slot ROMs, spare 4 KB, $D000-$FFFF         (II+)
    //   32 KB         slot ROMs in the first half, then $C000-$FFFF (IIe)
    std::string loadRom(const std::vector<uint8_t>& file, bool iie);

    bool hasDiskRom() const { return hasDiskRom_; }

    // The slot 6 boot ROM is only visible while a disk is mounted, so a
    // machine with an empty drive starts in BASIC instead of waiting on it.
    std::function<bool()> diskPresent;

    uint8_t mainByte(uint16_t a) const { return main_.read(a); }
    uint8_t auxByte (uint16_t a) const { return aux_[a]; }

private:
    bool auxFor(uint16_t a, bool write) const;

    Memory&                main_;
    const AppleIISwitches& sw_;
    std::array<uint8_t, 0x10000> aux_{};
    std::array<uint8_t, 0x3000>  rom_{};        // $D000-$FFFF
    std::array<uint8_t, 0x1000>  internal_{};   // IIe $C000-$CFFF
    std::array<uint8_t, 0x1000>  slots_{};      // $C000-$CFFF as cards supply it
    bool iie_ = true;
    bool hasDiskRom_ = false;
};
