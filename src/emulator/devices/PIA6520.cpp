#include "emulator/devices/PIA6520.h"
#include "gui/ui/Widgets.h"
#include <imgui.h>
#include <cstdio>

uint8_t PIA6520::peek(uint16_t off) const {
    const int   n = (off >> 1) & 1;
    const Port& p = port_[n];
    if (off & 1) return uint8_t((p.cr & 0x3F) | p.flags);
    if (!(p.cr & 0x04)) return p.ddr;
    const auto& in = n ? readB : readA;
    return uint8_t((p.out & p.ddr) | ((in ? in() : 0xFF) & ~p.ddr));
}

void PIA6520::write(uint16_t off, uint8_t v) {
    Port& p = port_[(off >> 1) & 1];
    if (off & 1)           p.cr  = v & 0x3F;
    else if (p.cr & 0x04)  p.out = v;
    else                   p.ddr = v;
}

std::string PIA6520::statusLine() const {
    char b[64];
    std::snprintf(b, sizeof b, "PA=$%02X PB=$%02X CRA=$%02X CRB=$%02X",
                  pins(0), pins(1), port_[0].cr | port_[0].flags, port_[1].cr | port_[1].flags);
    return b;
}

void PIA6520::drawPanelContent() {
    ui::PushMono();
    for (int i = 0; i < 2; ++i) {
        const Port& p = port_[i];
        ImGui::Text("Port %c  out $%02X  dir $%02X  control $%02X ", 'A' + i, p.out, p.ddr, p.cr);
        ImGui::SameLine();
        ui::FlagBit("IRQ", p.flags & 0x80);
        ImGui::NewLine();
    }
    ImGui::PopFont();
}
