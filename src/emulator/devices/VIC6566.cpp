#include "emulator/devices/VIC6566.h"
#include "emulator/devices/CharROM.h"
#include "emulator/devices/Memory.h"
#include "emulator/devices/ROM.h"
#include "emulator/core/Bus.h"
#include <imgui.h>
#include "gui/ui/Widgets.h"

#include <cstring>
#include <sstream>
#include <iomanip>

// ---------------------------------------------------------------------------
// Palette — measured VIC-II colours (Philip "Pepto" Timmermann)
// ---------------------------------------------------------------------------
const VIC6566::Color VIC6566::kPalette[16] = {
    {0x00,0x00,0x00}, {0xFF,0xFF,0xFF}, {0x88,0x39,0x32}, {0x67,0xB6,0xBD},
    {0x8B,0x3F,0x96}, {0x55,0xA0,0x49}, {0x40,0x31,0x8D}, {0xBF,0xCE,0x72},
    {0x8B,0x54,0x29}, {0x57,0x42,0x00}, {0xB8,0x69,0x62}, {0x50,0x50,0x50},
    {0x78,0x78,0x78}, {0x94,0xE0,0x89}, {0x78,0x69,0xC4}, {0x9F,0x9F,0x9F},
};

VIC6566::VIC6566() { reset(); }

// ---------------------------------------------------------------------------
// reset
// ---------------------------------------------------------------------------
void VIC6566::reset() {
    std::memset(reg_, 0, sizeof(reg_));
    std::memset(colorRAM_, 0x0E, sizeof(colorRAM_));

    // The real chip powers on with every register clear, so the screen stays
    // blank until the C64's KERNAL sets it up. A custom machine (no character
    // ROM connected) may have no KERNAL, so it gets a usable blue text screen.
    if (!charRom_) {
        reg_[REG_CR1]   = 0x1B;  // DEN=1, RSEL=1, YSCROLL=3
        reg_[REG_CR2]   = 0x08;  // CSEL=1
        reg_[REG_MPTR]  = 0x14;  // screen $0400, characters $1000
        reg_[REG_BORDC] = 0x0E;
        reg_[REG_BG0]   = 0x06;
    }

    bank_ = 0;
    rasterX_ = rasterY_ = 0;
    denLatch_ = badLine_ = display_ = false;
    vcBase_ = rc_ = 0;
    vBorder_ = mBorder_ = true;
    for (auto& s : spr_) s = Sprite{};
    anySprite_ = false;
    std::memset(sprMask_, 0, sizeof(sprMask_));

    for (int y = 0; y < HEIGHT; ++y)
        for (int x = 0; x < WIDTH; ++x) setPixel(x, y, 0);
    dirty_ = true;
}

void VIC6566::setPixel(int x, int y, uint8_t colour) {
    const Color& c = kPalette[colour & 0x0F];
    uint8_t* p = fb_.data() + (y * WIDTH + x) * 4;
    p[0] = c.r; p[1] = c.g; p[2] = c.b; p[3] = 0xFF;
}

uint8_t VIC6566::vread(uint16_t addr) const {
    addr &= 0x3FFF;
    if ((addr & 0x3000) == 0x1000 && !(bank_ & 1)) {
        if (charRom_) return charRom_->read(addr & 0x0FFF);
        if (!ram_) {
            const uint8_t ch = uint8_t(addr >> 3);
            const uint8_t v  = kCharROM[ch & 0x7F][addr & 7];
            return (ch & 0x80) ? uint8_t(~v) : v;
        }
    }
    const uint16_t abs = uint16_t(bank_ << 14 | addr);
    if (ram_) return ram_->read(abs);
    return bus_ ? bus_->peek(abs) : 0;
}

// ---------------------------------------------------------------------------
// clock — one phi2 cycle
// ---------------------------------------------------------------------------
void VIC6566::clock() {
    if (++rasterX_ >= CYCLES_PER_LINE) {
        endLine();
        rasterX_ = 0;
        if (++rasterY_ >= LINES_PER_FRAME) rasterY_ = 0;
        startLine();
    }
    if (rasterY_ == 0x30 && (reg_[REG_CR1] & 0x10)) denLatch_ = true;
    if (rasterX_ >= kFetchFirst && rasterX_ <= kFetchLast && !badLine_) checkBadLine();
    if (rasterX_ >= kDrawFirst && rasterX_ <= kDrawLast) drawBlock(rasterX_ - kDrawFirst);
}

void VIC6566::startLine() {
    badLine_ = false;
    if (rasterY_ == 0) { vcBase_ = 0; denLatch_ = false; }
    // Row 0 of the picture is line 31; the bottom border wraps past line 262.
    if (rasterY_ == (kFirstLine + HEIGHT) % LINES_PER_FRAME) dirty_ = true;
    if (rasterY_ == rasterCompare()) raise(0x01);

    const bool rsel = reg_[REG_CR1] & 0x08;
    if (rasterY_ == (rsel ? 251 : 247)) vBorder_ = true;
    if (rasterY_ == (rsel ? 51 : 55) && (reg_[REG_CR1] & 0x10)) vBorder_ = false;

    prepareSprites();
}

void VIC6566::checkBadLine() {
    if (!denLatch_ || rasterY_ < 0x30 || rasterY_ > 0xF7) return;
    if ((rasterY_ & 7) != (reg_[REG_CR1] & 7)) return;
    badLine_ = true;
    display_ = true;
    rc_      = 0;
    const uint16_t vm = uint16_t((reg_[REG_MPTR] & 0xF0) << 6);
    for (int i = 0; i < 40; ++i) {
        matrix_[i] = vread(uint16_t(vm + ((vcBase_ + i) & 0x3FF)));
        colour_[i] = colorRAM_[(vcBase_ + i) & 0x3FF];
    }
}

void VIC6566::endLine() {
    if (display_) {
        if (rc_ == 7) {
            vcBase_ = (vcBase_ + 40) & 0x3FF;
            display_ = false;
        } else {
            ++rc_;
        }
    }

    // Sprites: advance the rows just shown, then start any whose Y matches
    // this line. A sprite at Y appears from line Y+1.
    const uint16_t ptrs = uint16_t(((reg_[REG_MPTR] & 0xF0) << 6) + 0x3F8);
    anySprite_ = false;
    for (int i = 0; i < 8; ++i) {
        Sprite& s = spr_[i];
        const uint8_t bit = uint8_t(1 << i);
        if (s.active) {
            if ((reg_[REG_YEXP] & bit) && !s.yHold) {
                s.yHold = true;
            } else {
                s.yHold = false;
                if (++s.row >= 21) s.active = false;
            }
        }
        if (!s.active && (reg_[REG_SPREN] & bit) && reg_[i * 2 + 1] == (rasterY_ & 0xFF)) {
            s.active = true;
            s.yHold  = false;
            s.row    = 0;
        }
        if (s.active) {
            const uint16_t a = uint16_t(vread(uint16_t(ptrs + i)) * 64 + s.row * 3);
            s.data = uint32_t(vread(a)) << 16 | uint32_t(vread(uint16_t(a + 1))) << 8 | vread(uint16_t(a + 2));
            anySprite_ = true;
        }
    }
}

// ---------------------------------------------------------------------------
// prepareSprites — merge this line's sprites into one buffer. Lower numbers
// win; every overlap of two visible pixels is a sprite-sprite collision.
// ---------------------------------------------------------------------------
void VIC6566::prepareSprites() {
    std::memset(sprMask_, 0, sizeof(sprMask_));
    if (!anySprite_) return;

    uint8_t hits = 0;
    for (int i = 0; i < 8; ++i) {
        const Sprite& s = spr_[i];
        if (!s.active || !s.data) continue;
        const uint8_t bit   = uint8_t(1 << i);
        const bool    multi = reg_[REG_SPRMC] & bit;
        const int     xs    = (reg_[REG_XEXP] & bit) ? 2 : 1;
        const int     x0    = (reg_[i * 2] | ((reg_[0x10] & bit) ? 0x100 : 0)) - 24 + BORDER_X;
        for (int p = 0; p < 24 * xs; ++p) {
            const int n = p / xs;
            uint8_t col;
            if (multi) {
                const int v = (s.data >> (22 - (n & ~1))) & 3;
                if (!v) continue;
                col = v == 1 ? reg_[0x25] : v == 2 ? reg_[0x27 + i] : reg_[0x26];
            } else {
                if (!((s.data >> (23 - n)) & 1)) continue;
                col = reg_[0x27 + i];
            }
            int x = x0 + p;
            if (x >= 504 - 24 + BORDER_X) x -= 504;      // wraps at the left edge
            if (x < 0 || x >= WIDTH) continue;
            if (sprMask_[x]) {
                hits |= sprMask_[x] | bit;
            } else {
                sprColor_[x]  = col & 0x0F;
                sprBehind_[x] = reg_[REG_SPRPR] & bit;
            }
            sprMask_[x] |= bit;
        }
    }
    if (hits) {
        if (!reg_[REG_M2M]) raise(0x04);
        reg_[REG_M2M] |= hits;
    }
}

// ---------------------------------------------------------------------------
// drawBlock — eight pixels at picture column block*8
// ---------------------------------------------------------------------------
void VIC6566::drawBlock(int block) {
    int y = rasterY_ - kFirstLine;
    if (y < 0) y += LINES_PER_FRAME;
    const bool visible = y < HEIGHT;

    const uint8_t cr1 = reg_[REG_CR1], cr2 = reg_[REG_CR2];
    const bool ecm = cr1 & 0x40, bmm = cr1 & 0x20, mcm = cr2 & 0x10;
    const int  xscroll = cr2 & 7;

    // Fetch this column's graphics byte.
    const int col = block - BORDER_X / 8;
    if (col >= 0 && col < 40) {
        uint16_t a;
        if (!display_)  a = 0x3FFF;
        else if (bmm)   a = uint16_t(((reg_[REG_MPTR] & 0x08) << 10) | (((vcBase_ + col) & 0x3FF) << 3) | rc_);
        else            a = uint16_t(((reg_[REG_MPTR] & 0x0E) << 10) | (matrix_[col] << 3) | rc_);
        if (ecm) a &= 0xF9FF;
        gfx_[col] = vread(a);
    }

    if (!visible && !anySprite_) return;

    const int left  = (cr2 & 0x08) ? BORDER_X : BORDER_X + 7;
    const int right = (cr2 & 0x08) ? BORDER_X + 320 : BORDER_X + 311;

    for (int i = 0; i < 8; ++i) {
        const int x = block * 8 + i;

        // Border flip-flop.
        if (x == right) mBorder_ = true;
        if (x == left && !vBorder_) mBorder_ = false;

        // Graphics pixel.
        uint8_t colour = reg_[REG_BG0];
        bool    fg     = false;
        const int gx = x - BORDER_X - xscroll;
        if (gx >= 0 && gx < 320 && !vBorder_) {
            const int     c    = gx >> 3;
            const int     bitn = 7 - (gx & 7);
            const uint8_t g    = gfx_[c];
            const uint8_t ch   = display_ ? matrix_[c] : 0;
            const uint8_t cc   = display_ ? colour_[c] : 0;
            const bool    one  = (g >> bitn) & 1;
            const int     two  = (g >> (bitn & ~1)) & 3;

            if (ecm && (bmm || mcm)) {               // invalid modes: black
                colour = 0;
                fg = mcm ? (two & 2) : one;
            } else if (bmm) {
                if (mcm) {
                    colour = two == 0 ? reg_[REG_BG0] : two == 1 ? ch >> 4 : two == 2 ? ch : cc;
                    fg = two & 2;
                } else {
                    colour = one ? ch >> 4 : ch;
                    fg = one;
                }
            } else if (mcm && (cc & 8)) {
                colour = two == 3 ? (cc & 7) : reg_[REG_BG0 + two];
                fg = two & 2;
            } else {
                colour = one ? (mcm ? cc & 7 : cc) : reg_[REG_BG0 + (ecm ? ch >> 6 : 0)];
                fg = one;
            }
        }

        // Sprites.
        if (const uint8_t m = sprMask_[x]) {
            if (fg) {
                if (!reg_[REG_M2D]) raise(0x02);
                reg_[REG_M2D] |= m;
            }
            if (!(fg && sprBehind_[x])) colour = sprColor_[x];
        }

        if (visible) setPixel(x, y, mBorder_ ? reg_[REG_BORDC] : colour);
    }
}

// ---------------------------------------------------------------------------
// Registers. Unused bits read as 1.
// ---------------------------------------------------------------------------
uint8_t VIC6566::peek(uint16_t off) const {
    const uint8_t reg = off & 0x3F;
    if (reg >= 0x2F) return 0xFF;
    switch (reg) {
        case REG_CR1:  return uint8_t((reg_[REG_CR1] & 0x7F) | ((rasterY_ & 0x100) >> 1));
        case REG_RSTR: return uint8_t(rasterY_);
        case REG_CR2:  return reg_[reg] | 0xC0;
        case REG_MPTR: return reg_[reg] | 0x01;
        case REG_ISR:  return uint8_t(reg_[REG_ISR] | 0x70 | (irqAsserted() ? 0x80 : 0));
        case REG_IEN:  return reg_[reg] | 0xF0;
        default:       return reg >= REG_BORDC ? reg_[reg] | 0xF0 : reg_[reg];
    }
}

uint8_t VIC6566::read(uint16_t off) const {
    const uint8_t v   = peek(off);
    const uint8_t reg = off & 0x3F;
    if (reg == REG_M2M || reg == REG_M2D) reg_[reg] = 0;   // cleared by reading
    return v;
}

void VIC6566::write(uint16_t off, uint8_t val) {
    const uint8_t reg = off & 0x3F;
    if (reg >= 0x2F || reg == REG_M2M || reg == REG_M2D) return;
    switch (reg) {
        case REG_ISR:
            reg_[REG_ISR] &= uint8_t(~val & 0x0F);         // writing 1 acknowledges
            break;
        case REG_CR1:
        case REG_RSTR: {
            const uint16_t before = rasterCompare();
            reg_[reg] = val;
            if (rasterCompare() != before && rasterCompare() == rasterY_) raise(0x01);
            break;
        }
        default:
            reg_[reg] = val;
            break;
    }
}

// ---------------------------------------------------------------------------
// Panel
// ---------------------------------------------------------------------------
void VIC6566::drawPanelContent() {

    // Colour swatch helper using VIC-II NTSC palette
    auto swatch = [](uint8_t idx) {
        idx &= 0x0F;
        const Color& c = kPalette[idx];
        ImGui::ColorButton("##c", ImVec4(c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, 1.0f),
            ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoBorder,
            ImVec2(14, 14));
    };

    if (ImGui::CollapsingHeader("Raster", ImGuiTreeNodeFlags_DefaultOpen)) {
        int rasterCompare = ((reg_[REG_CR1] & 0x80) << 1) | reg_[REG_RSTR];
        ImGui::Text("Current   $%03X  (%d)", rasterY_, rasterY_);
        ImGui::Text("Compare   $%03X  (%d)", rasterCompare, rasterCompare);
        ImGui::Text("ISR $%02X  IEN $%02X",
            (unsigned)reg_[REG_ISR], (unsigned)reg_[REG_IEN]);
    }

    if (ImGui::CollapsingHeader("Colours", ImGuiTreeNodeFlags_DefaultOpen)) {
        auto row = [&](const char* label, uint8_t regIdx) {
            ImGui::PushID(regIdx);
            ImGui::Text("%-10s $%X  ", label, (unsigned)(reg_[regIdx] & 0x0F));
            ImGui::SameLine();
            swatch(reg_[regIdx] & 0x0F);
            ImGui::PopID();
        };
        row("Border",  REG_BORDC);
        row("BG0",     REG_BG0);
        row("BG1",     REG_BG1);
        row("BG2",     REG_BG2);
        row("BG3",     REG_BG3);
    }

    if (ImGui::CollapsingHeader("Control")) {
        const bool den  = (reg_[REG_CR1] & 0x10) != 0;
        const bool bm   = (reg_[REG_CR1] & 0x20) != 0;
        const bool ecm  = (reg_[REG_CR1] & 0x40) != 0;
        const bool mcm  = (reg_[REG_CR2] & 0x10) != 0;
        ImGui::Text("CR1 $%02X  CR2 $%02X  MPTR $%02X",
            (unsigned)reg_[REG_CR1],
            (unsigned)reg_[REG_CR2],
            (unsigned)reg_[REG_MPTR]);
        ImGui::SameLine();
        ui::FlagBit("DEN", den);
        ui::ModeBit("BM",  bm);
        ui::ModeBit("ECM", ecm);
        ui::ModeBit("MCM", mcm);
        ImGui::NewLine();
        const uint16_t base = uint16_t(bank_ << 14);
        ImGui::Text("Bank %d   Screen $%04X   %s $%04X", bank_,
            base | ((reg_[REG_MPTR] & 0xF0) << 6),
            bm ? "Bitmap" : "Chars",
            base | (bm ? ((reg_[REG_MPTR] & 0x08) << 10) : ((reg_[REG_MPTR] & 0x0E) << 10)));
    }

    if (ImGui::CollapsingHeader("Sprites", ImGuiTreeNodeFlags_DefaultOpen)) {
        for (int i = 0; i < 8; ++i) {
            const bool on = reg_[REG_SPREN] & (1 << i);
            const int  x  = reg_[i * 2] | ((reg_[0x10] >> i & 1) << 8);
            ImGui::PushID(100 + i);
            swatch(reg_[0x27 + i]);
            ImGui::SameLine();
            if (on) ImGui::Text("%d  X %3d  Y %3d", i, x, reg_[i * 2 + 1]);
            else    ImGui::TextDisabled("%d  off", i);
            ImGui::PopID();
        }
    }
}

std::string VIC6566::statusLine() const {
    const bool den = (reg_[REG_CR1] & 0x10) != 0;
    std::ostringstream ss;
    ss << std::uppercase << std::hex << std::setfill('0');
    ss << "Raster:$" << std::setw(3) << rasterY_
       << "  BG:$"   << std::setw(2) << (int)(reg_[REG_BG0] & 0x0F)
       << "  "       << (den ? "DEN" : "   ");
    return ss.str();
}

