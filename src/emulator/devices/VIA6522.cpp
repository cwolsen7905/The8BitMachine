#include "emulator/devices/VIA6522.h"
#include "gui/ui/Widgets.h"
#include <imgui.h>
#include <cstdio>

void VIA6522::reset() {
    ora_ = orb_ = ddra_ = ddrb_ = 0;
    t1_ = t1Latch_ = t2_ = 0xFFFF;
    t2LatchLo_ = 0xFF;
    t1Armed_ = t2Armed_ = t1Reload_ = false;
    sr_ = acr_ = pcr_ = ier_ = ifr_ = 0;
    ca1_ = cb1_ = ca2_ = cb2_ = true;
    srTimer_ = 0; srOut_ = false;
    changed();
}

void VIA6522::clock() {
    if (t1Reload_) {
        t1_ = t1Latch_;
        t1Reload_ = false;
    } else if (t1_-- == 0) {
        if (t1Armed_) {
            ifr_ |= 0x40;
            if (!(acr_ & 0x40)) t1Armed_ = false;
        }
        if (acr_ & 0x40) t1Reload_ = true;
    }
    if (!(acr_ & 0x20) && t2_-- == 0 && t2Armed_) {
        ifr_ |= 0x20;
        t2Armed_ = false;
    }
    if (srFreeRun() && --srTimer_ < 0) {
        srTimer_ = t2LatchLo_ + 1;
        srOut_ = sr_ & 0x80;
        sr_ = uint8_t(sr_ << 1 | sr_ >> 7);
    }
}

uint8_t VIA6522::peek(uint16_t off) const {
    switch (off & 0x0F) {
        case 0x0: return uint8_t((orb_ & ddrb_) | ((readB ? readB() : 0xFF) & ~ddrb_));
        case 0x1: case 0xF: return (readA ? readA() : 0xFF) & portAPins();
        case 0x2: return ddrb_;
        case 0x3: return ddra_;
        case 0x4: return uint8_t(t1_);
        case 0x5: return uint8_t(t1_ >> 8);
        case 0x6: return uint8_t(t1Latch_);
        case 0x7: return uint8_t(t1Latch_ >> 8);
        case 0x8: return uint8_t(t2_);
        case 0x9: return uint8_t(t2_ >> 8);
        case 0xA: return sr_;
        case 0xB: return acr_;
        case 0xC: return pcr_;
        case 0xD: return uint8_t(ifr_ | (irqAsserted() ? 0x80 : 0));
        default:  return uint8_t(ier_ | 0x80);
    }
}

uint8_t VIA6522::read(uint16_t off) const {
    const uint8_t v = peek(off);
    switch (off & 0x0F) {            // reading a register acknowledges its flags
        case 0x0: ifr_ &= ~0x18; break;
        case 0x1: ifr_ &= ~0x03; break;
        case 0x4: ifr_ &= ~0x40; break;
        case 0x8: ifr_ &= ~0x20; break;
        case 0xA: ifr_ &= ~0x04; break;
        default: break;
    }
    return v;
}

void VIA6522::applyPCR() {
    // Manual output modes: 110 drives the line low, 111 drives it high.
    const int a = (pcr_ >> 1) & 7, b = (pcr_ >> 5) & 7;
    ca2_ = a != 6;
    cb2_ = b != 6;
}

void VIA6522::write(uint16_t off, uint8_t v) {
    switch (off & 0x0F) {
        case 0x0: orb_ = v; ifr_ &= ~0x18; changed(); break;
        case 0x1: ora_ = v; ifr_ &= ~0x03; changed(); break;
        case 0xF: ora_ = v; changed(); break;
        case 0x2: ddrb_ = v; changed(); break;
        case 0x3: ddra_ = v; changed(); break;
        case 0x4: case 0x6: t1Latch_ = uint16_t((t1Latch_ & 0xFF00) | v); break;
        case 0x7: t1Latch_ = uint16_t((t1Latch_ & 0x00FF) | v << 8); ifr_ &= ~0x40; break;
        case 0x5:
            t1Latch_ = uint16_t((t1Latch_ & 0x00FF) | v << 8);
            t1_ = t1Latch_; t1Armed_ = true; t1Reload_ = false; ifr_ &= ~0x40;
            break;
        case 0x8: t2LatchLo_ = v; break;
        case 0x9: t2_ = uint16_t(v << 8 | t2LatchLo_); t2Armed_ = true; ifr_ &= ~0x20; break;
        case 0xA: sr_ = v; ifr_ &= ~0x04; break;
        case 0xB: acr_ = v; break;
        case 0xC: pcr_ = v; applyPCR(); changed(); break;
        case 0xD: ifr_ &= ~(v & 0x7F); break;
        case 0xE: if (v & 0x80) ier_ |= v & 0x7F; else ier_ &= ~v; break;
    }
}

std::string VIA6522::statusLine() const {
    char b[64];
    std::snprintf(b, sizeof b, "T1=$%04X T2=$%04X IFR=$%02X IER=$%02X", t1_, t2_, ifr_, ier_);
    return b;
}

void VIA6522::drawPanelContent() {
    ui::PushMono();
    ImGui::Text("Port A  out $%02X  dir $%02X  pins $%02X", ora_, ddra_, peek(0xF));
    ImGui::Text("Port B  out $%02X  dir $%02X  pins $%02X", orb_, ddrb_, peek(0x0));
    ImGui::Text("Timer 1 $%04X  latch $%04X  %s", t1_, t1Latch_, (acr_ & 0x40) ? "free-run" : "one-shot");
    ImGui::Text("Timer 2 $%04X", t2_);
    ImGui::Text("SR $%02X  ACR $%02X  PCR $%02X  IER $%02X", sr_, acr_, pcr_, ier_);
    ImGui::TextUnformatted("IFR ");
    ImGui::SameLine();
    static const char* const kNames[7] = { "CA2", "CA1", "SR", "CB2", "CB1", "T2", "T1" };
    for (int i = 6; i >= 0; --i) ui::FlagBit(kNames[i], ifr_ & (1 << i), 8.0f);
    ImGui::NewLine();
    ImGui::PopFont();
}
