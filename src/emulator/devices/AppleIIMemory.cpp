#include "emulator/devices/AppleIIMemory.h"
#include <algorithm>

std::string AppleIIMemory::loadRom(const std::vector<uint8_t>& f, bool iie) {
    const size_t n = f.size();
    const bool ok = iie ? (n == 0x4000 || n == 0x8000) : (n == 0x3000 || n == 0x5000);
    if (!ok)
        return iie ? "An Apple IIe ROM is 16 KB or 32 KB; this file is " + std::to_string(n) + " bytes."
                   : "An Apple II+ ROM is 12 KB or 20 KB; this file is " + std::to_string(n) + " bytes.";
    iie_ = iie;
    slots_.fill(0xFF);
    internal_.fill(0xFF);
    std::copy(f.end() - 0x3000, f.end(), rom_.begin());
    if (iie)         std::copy(f.end() - 0x4000, f.end() - 0x3000, internal_.begin());
    if (n >= 0x5000) std::copy(f.begin(), f.begin() + 0x1000, slots_.begin());
    static const uint8_t kSig[8] = { 0xA2, 0x20, 0xA0, 0x00, 0xA2, 0x03, 0x86, 0x3C };
    hasDiskRom_ = std::equal(kSig, kSig + 8, slots_.begin() + 0x600);
    return "";
}

bool AppleIIMemory::auxFor(uint16_t a, bool write) const {
    if (!iie_) return false;
    if (a < 0x0200 || a >= 0xD000) return sw_.altZp;
    if (sw_.store80) {
        if (a >= 0x0400 && a < 0x0800) return sw_.page2;
        if (a >= 0x2000 && a < 0x4000 && sw_.hires) return sw_.page2;
    }
    return write ? sw_.ramWrt : sw_.ramRd;
}

// The language card's second $D000 bank lives in the 4 KB hidden under I/O.
static uint16_t lcAddress(uint16_t a, bool bank2) {
    return (a < 0xE000 && !bank2) ? uint16_t(a - 0x1000) : a;
}

uint8_t AppleIIMemory::read(uint16_t a) const {
    if (a >= 0xD000) {
        if (!sw_.lcReadRam) return rom_[a - 0xD000];
        const uint16_t m = lcAddress(a, sw_.lcBank2);
        return auxFor(a, false) ? aux_[m] : main_.read(m);
    }
    if (a >= 0xC000) {
        if (iie_) {
            const bool c3 = (a >> 8) == 0xC3 && !sw_.slotC3Rom;
            if (sw_.intCxRom || c3 || a >= 0xC800) return internal_[a - 0xC000];
        }
        if ((a >> 8) == 0xC6 && !(diskPresent && diskPresent())) return 0xFF;
        return slots_[a - 0xC000];
    }
    return auxFor(a, false) ? aux_[a] : main_.read(a);
}

void AppleIIMemory::write(uint16_t a, uint8_t v) {
    if (a >= 0xC000 && a < 0xD000) return;
    uint16_t m = a;
    if (a >= 0xD000) {
        if (!sw_.lcWrite) return;
        m = lcAddress(a, sw_.lcBank2);
    }
    if (auxFor(a, true)) aux_[m] = v;
    else                 main_.write(m, v);
}
