#include "emulator/devices/AppleIIIO.h"
#include <imgui.h>
#include <cstdio>

void AppleIIIO::reset() {
    sw_ = AppleIISwitches{};
    key_ = 0;
    keyDown_ = false;
    for (bool& b : button_) b = false;
    speaker_ = false;
    paddleT0_ = 0;
    cycles_ = 1u << 20;        // paddles start timed out
}

void AppleIIIO::pressKey(uint8_t ascii) { key_ = ascii | 0x80; }

uint8_t AppleIIIO::peek(uint16_t off) const {
    auto flag = [this](bool b) { return uint8_t((b ? 0x80 : 0) | (key_ & 0x7F)); };
    if (off <= 0x0F) return key_;
    if (off <= 0x1F) {
        if (!iie_) return key_;
        switch (off) {
            case 0x10: return flag(keyDown_);
            case 0x11: return flag(sw_.lcBank2);
            case 0x12: return flag(sw_.lcReadRam);
            case 0x13: return flag(sw_.ramRd);
            case 0x14: return flag(sw_.ramWrt);
            case 0x15: return flag(sw_.intCxRom);
            case 0x16: return flag(sw_.altZp);
            case 0x17: return flag(sw_.slotC3Rom);
            case 0x18: return flag(sw_.store80);
            case 0x19: return flag(!vblank_);
            case 0x1A: return flag(sw_.text);
            case 0x1B: return flag(sw_.mixed);
            case 0x1C: return flag(sw_.page2);
            case 0x1D: return flag(sw_.hires);
            case 0x1E: return flag(sw_.altChar);
            case 0x1F: return flag(sw_.col80);
        }
    }
    if (off >= 0x61 && off <= 0x63) return button_[off - 0x61] ? 0x80 : 0x00;
    if (off >= 0x64 && off <= 0x67)
        return cycles_ - paddleT0_ < uint64_t(paddle_[off - 0x64]) * 11 + 8 ? 0x80 : 0x00;
    // Nothing drives the bus: a real machine returns whatever the video
    // scanner last fetched. Zero is the safe choice, since these addresses
    // are tested through bit 7.
    return 0x00;
}

uint8_t AppleIIIO::read(uint16_t off) const {
    const uint8_t v = peek(off);
    const_cast<AppleIIIO*>(this)->access(off, false);
    return v;
}

void AppleIIIO::write(uint16_t off, uint8_t) { access(off, true); }

void AppleIIIO::access(uint16_t off, bool isWrite) {
    if (off <= 0x0F) {
        if (!isWrite || !iie_) return;
        const bool on = off & 1;
        switch (off >> 1) {
            case 0: sw_.store80   = on; break;
            case 1: sw_.ramRd     = on; break;
            case 2: sw_.ramWrt    = on; break;
            case 3: sw_.intCxRom  = on; break;
            case 4: sw_.altZp     = on; break;
            case 5: sw_.slotC3Rom = on; break;
            case 6: sw_.col80     = on; break;
            case 7: sw_.altChar   = on; break;
        }
        return;
    }
    if (off == 0x10 || (off <= 0x1F && (isWrite || !iie_))) { key_ &= 0x7F; return; }
    if (off >= 0x30 && off <= 0x3F) { speaker_ = !speaker_; return; }
    switch (off) {
        case 0x50: sw_.text  = false; return;
        case 0x51: sw_.text  = true;  return;
        case 0x52: sw_.mixed = false; return;
        case 0x53: sw_.mixed = true;  return;
        case 0x54: sw_.page2 = false; return;
        case 0x55: sw_.page2 = true;  return;
        case 0x56: sw_.hires = false; return;
        case 0x57: sw_.hires = true;  return;
        case 0x70: paddleT0_ = cycles_; return;
        default: break;
    }
    if (off >= 0x80 && off <= 0x8F) {
        const bool odd = off & 1;
        sw_.lcBank2   = !(off & 8);
        sw_.lcReadRam = (off & 3) == 0 || (off & 3) == 3;
        // Two reads in a row of an odd address unlock writing.
        if (!odd)                             sw_.lcWrite = false;
        else if (!isWrite && sw_.lcPreWrite)  sw_.lcWrite = true;
        sw_.lcPreWrite = odd && !isWrite;
    }
}

void AppleIIIO::drawPanelContent() {
    if (ImGui::CollapsingHeader("Keyboard", ImGuiTreeNodeFlags_DefaultOpen)) {
        const uint8_t k = key_ & 0x7F;
        ImGui::Text("Latch   $%02X  ('%c')", k, k >= 0x20 && k < 0x7F ? k : '.');
        ImGui::Text("Strobe  %s", (key_ & 0x80) ? "waiting" : "clear");
    }
    if (ImGui::CollapsingHeader("Soft switches", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::RadioButton("Text", sw_.text))      sw_.text = true;
        ImGui::SameLine();
        if (ImGui::RadioButton("Graphics", !sw_.text)) sw_.text = false;
        ImGui::BeginDisabled(sw_.text);
        if (ImGui::RadioButton("Lo-res", !sw_.hires))  sw_.hires = false;
        ImGui::SameLine();
        if (ImGui::RadioButton("Hi-res", sw_.hires))   sw_.hires = true;
        ImGui::SameLine(0.0f, 16.0f);
        ImGui::Checkbox("Mixed", &sw_.mixed);
        ImGui::EndDisabled();
        if (ImGui::RadioButton("Page 1", !sw_.page2))  sw_.page2 = false;
        ImGui::SameLine();
        if (ImGui::RadioButton("Page 2", sw_.page2))   sw_.page2 = true;
    }
    if (ImGui::CollapsingHeader("Memory")) {
        ImGui::Text("$D000-$FFFF  %s, bank %d, %s", sw_.lcReadRam ? "RAM" : "ROM",
                    sw_.lcBank2 ? 2 : 1, sw_.lcWrite ? "writable" : "protected");
        if (iie_)
            ImGui::Text("Aux RAM  read %s  write %s  zero page %s", sw_.ramRd ? "on" : "off",
                        sw_.ramWrt ? "on" : "off", sw_.altZp ? "on" : "off");
    }
}

std::string AppleIIIO::statusLine() const {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "KBD $%02X  %s  PAGE%d", key_ & 0x7F,
        sw_.text ? "TEXT" : (sw_.hires ? "HIRES" : "LORES"), sw_.page2 ? 2 : 1);
    return buf;
}
