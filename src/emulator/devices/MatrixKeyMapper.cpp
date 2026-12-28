#include "emulator/devices/MatrixKeyMapper.h"

#include <SDL.h>
#include <algorithm>
#include <cstring>

// In these grids '_' stands for the left-arrow key, '^' for up-arrow and '\\'
// for the pound sign: the ASCII codes those glyphs share on the originals.

// C64: rows are CIA1 port A bits, columns are port B bits.
const MatrixKeyMapper::Grid& MatrixKeyMapper::c64() {
    static const Grid g = {
        { "DEL", "RET", "CRSR_R", "F7",   "F1",  "F3",  "F5", "CRSR_D" },
        { "3#",  "w",   "a",      "4$",   "z",   "s",   "e",  "LSH"    },
        { "5%",  "r",   "d",      "6&",   "c",   "f",   "t",  "x"      },
        { "7'",  "y",   "g",      "8(",   "b",   "h",   "u",  "v"      },
        { "9)",  "i",   "j",      "0",    "m",   "k",   "o",  "n"      },
        { "+",   "p",   "l",      "-",    ".>",  ":[",  "@",  ",<"     },
        { "\\",  "*",   ";]",     "HOME", "RSH", "=",   "^",  "/?"     },
        { "1!",  "_",   "CTRL",   "2\"",  "SPC", "CBM", "q",  "STOP"   },
    };
    return g;
}

// VIC-20: rows are VIA2 port A bits, columns are port B bits.
const MatrixKeyMapper::Grid& MatrixKeyMapper::vic20() {
    static const Grid g = {
        { "1!",  "_",   "CTRL",   "STOP",   "SPC", "CBM", "q",  "2\"" },
        { "3#",  "w",   "a",      "LSH",    "z",   "s",   "e",  "4$"  },
        { "5%",  "r",   "d",      "x",      "c",   "f",   "t",  "6&"  },
        { "7'",  "y",   "g",      "v",      "b",   "h",   "u",  "8("  },
        { "9)",  "i",   "j",      "n",      "m",   "k",   "o",  "0"   },
        { "+",   "p",   "l",      ",<",     ".>",  ":[",  "@",  "-"   },
        { "\\",  "*",   ";]",     "/?",     "RSH", "=",   "^",  "HOME"},
        { "DEL", "RET", "CRSR_R", "CRSR_D", "F1",  "F3",  "F5", "F7"  },
    };
    return g;
}

// PET graphics keyboard: every symbol has its own unshifted key.
const MatrixKeyMapper::Grid& MatrixKeyMapper::pet() {
    static const Grid g = {
        { "!",   "#", "%",   "&",  "(",    "_",   "HOME",   "CRSR_R" },
        { "\"",  "$", "'",   "\\", ")",    "",    "CRSR_D", "DEL"    },
        { "q",   "e", "t",   "u",  "o",    "^",   "7",      "9"      },
        { "w",   "r", "y",   "i",  "p",    "",    "8",      "/"      },
        { "a",   "d", "g",   "j",  "l",    "",    "4",      "6"      },
        { "s",   "f", "h",   "k",  ":",    "",    "5",      "*"      },
        { "z",   "c", "b",   "m",  ";",    "RET", "1",      "3"      },
        { "x",   "v", "n",   ",",  "?",    "",    "2",      "+"      },
        { "LSH", "@", "]",   "",   ">",    "RSH", "0",      "-"      },
        { "RVS", "[", "SPC", "<",  "STOP", "",    ".",      "="      },
    };
    return g;
}

// ZX Spectrum: rows are the half-rows selected by A8-A15; the second legend
// is reached with Symbol Shift, not Caps Shift.
const MatrixKeyMapper::Grid& MatrixKeyMapper::spectrum() {
    static const Grid g = {
        { "LSH",  "z:",  "x\\", "c?", "v/" },
        { "a",    "s",   "d",   "f",  "g"  },
        { "q",    "w",   "e",   "r<", "t>" },
        { "1!",   "2@",  "3#",  "4$", "5%" },
        { "0_",   "9)",  "8(",  "7'", "6&" },
        { "p\"",  "o;",  "i",   "u",  "y"  },
        { "RET",  "l=",  "k+",  "j-", "h^" },
        { "SPC",  "SYM", "m.",  "n,", "b*" },
    };
    return g;
}

// ---------------------------------------------------------------------------

MatrixKeyMapper::MatrixKeyMapper(const Grid& grid, SetFn set, std::function<void()> clear)
    : set_(std::move(set)), clear_(std::move(clear))
{
    for (int r = 0; r < (int)grid.size(); ++r) {
        for (int c = 0; c < (int)grid[r].size(); ++c) {
            const char* t = grid[r][c];
            const size_t n = std::strlen(t);
            if (n == 0) continue;
            const bool isNamed = n > 2 || (n == 2 && t[0] == 'F');
            if (isNamed) { named_[t] = { r, c }; continue; }
            plain_[t[0]] = { r, c };
            if (n == 2) shifted_[t[1]] = { r, c };
        }
    }
}

MatrixKeyMapper::Cell MatrixKeyMapper::named(const char* n) const {
    auto it = named_.find(n);
    return it == named_.end() ? Cell{} : it->second;
}

// The character a US host keyboard shows for this key.
static char hostChar(int sym, bool shift) {
    if (sym < 0x20 || sym > 0x7E) return 0;
    if (!shift || (sym >= 'a' && sym <= 'z')) return static_cast<char>(sym);
    static const char kPairs[] = "1!2@3#4$5%6^7&8*9(0)-_=+[{]}\\|;:'\",<.>/?`~";
    for (const char* p = kPairs; *p; p += 2)
        if (*p == sym) return p[1];
    return static_cast<char>(sym);   // already a shifted keysym
}

bool MatrixKeyMapper::resolve(int sym, Cell& cell, Shift& shift) const {
    const Shift pass = hostShift_ ? Shift::On : Shift::Off;
    const bool isSpectrum = named_.count("SYM") != 0;

    auto key = [&](const char* n, Shift s) { cell = named(n); shift = s; return cell.valid(); };
    auto chr = [&](char c, Shift s) {
        auto it = plain_.find(c);
        if (it == plain_.end()) return false;
        cell = it->second; shift = s; return true;
    };

    switch (sym) {
        case SDLK_RETURN: case SDLK_KP_ENTER: return key("RET", pass);
        case SDLK_SPACE:  return key("SPC", isSpectrum ? Shift::Off : pass);
        case SDLK_BACKSPACE: case SDLK_DELETE:
            return isSpectrum ? chr('0', Shift::On) : key("DEL", Shift::Off);
        case SDLK_INSERT: return key("DEL", Shift::On);
        case SDLK_ESCAPE: return isSpectrum ? key("SPC", Shift::On) : key("STOP", pass);
        case SDLK_HOME:   return key("HOME", pass);
        case SDLK_END:    return key("RVS", pass);
        case SDLK_LEFT:   return isSpectrum ? chr('5', Shift::On) : key("CRSR_R", Shift::On);
        case SDLK_RIGHT:  return isSpectrum ? chr('8', Shift::On) : key("CRSR_R", Shift::Off);
        case SDLK_UP:     return isSpectrum ? chr('7', Shift::On) : key("CRSR_D", Shift::On);
        case SDLK_DOWN:   return isSpectrum ? chr('6', Shift::On) : key("CRSR_D", Shift::Off);
        case SDLK_F1:     return key("F1", pass);
        case SDLK_F2:     return key("F1", Shift::On);
        case SDLK_F3:     return key("F3", pass);
        case SDLK_F4:     return key("F3", Shift::On);
        case SDLK_F5:     return key("F5", pass);
        case SDLK_F6:     return key("F5", Shift::On);
        case SDLK_F7:     return key("F7", pass);
        case SDLK_KP_PLUS:     return chr('+', Shift::Off);
        case SDLK_KP_MINUS:    return chr('-', Shift::Off);
        case SDLK_KP_MULTIPLY: return chr('*', Shift::Off);
        case SDLK_KP_DIVIDE:   return chr('/', Shift::Off);
        case SDLK_KP_PERIOD:   return chr('.', Shift::Off);
        case SDLK_KP_0:        return chr('0', Shift::Off);
        default: break;
    }
    if (sym >= SDLK_KP_1 && sym <= SDLK_KP_9)
        return chr(static_cast<char>('1' + (sym - SDLK_KP_1)), Shift::Off);

    char c = hostChar(sym, hostShift_);
    if (c == 0) return false;
    if (c == '`') c = '_';
    // With Alt held on a Spectrum the user is driving Symbol Shift by hand.
    if (c >= 'a' && c <= 'z') return chr(c, pass);
    if (chr(c, Shift::Off)) return true;
    auto it = shifted_.find(c);
    if (it != shifted_.end()) {
        cell  = it->second;
        shift = isSpectrum ? Shift::Symbol : Shift::On;
        return true;
    }
    return false;
}

void MatrixKeyMapper::apply() {
    // The most recent key decides Shift; with nothing held the host's does.
    Shift s = hostShift_ ? Shift::On : Shift::Off;
    if (!held_.empty()) s = held_.back().shift;

    const Cell lsh = named("LSH"), sym = named("SYM"), ctrl = named("CTRL"), cbm = named("CBM");
    if (lsh.valid())  set_(lsh.row,  lsh.col,  s == Shift::On);
    if (sym.valid())  set_(sym.row,  sym.col,  s == Shift::Symbol || hostAlt_ || hostCtrl_);
    if (ctrl.valid()) set_(ctrl.row, ctrl.col, hostCtrl_);
    if (cbm.valid())  set_(cbm.row,  cbm.col,  hostAlt_);
    for (const auto& h : held_) set_(h.cell.row, h.cell.col, true);
}

void MatrixKeyMapper::keyEvent(int sym, bool pressed) {
    switch (sym) {
        case SDLK_LSHIFT: case SDLK_RSHIFT: hostShift_ = pressed; apply(); return;
        case SDLK_LCTRL:  case SDLK_RCTRL:  hostCtrl_  = pressed; apply(); return;
        case SDLK_LALT:   case SDLK_RALT:   hostAlt_   = pressed; apply(); return;
        case SDLK_PAGEUP: if (pressed && onRestore) onRestore();   return;
        default: break;
    }
    const auto it = std::find_if(held_.begin(), held_.end(),
                                 [sym](const Held& h) { return h.sym == sym; });
    if (pressed) {
        if (it != held_.end()) return;   // host auto-repeat
        Held h{ sym, {}, Shift::Off };
        if (!resolve(sym, h.cell, h.shift)) return;
        held_.push_back(h);
    } else {
        // Release whatever the press resolved to, even if Shift has changed.
        if (it == held_.end()) return;
        const Cell c = it->cell;
        held_.erase(it);
        set_(c.row, c.col, false);
    }
    apply();
}

void MatrixKeyMapper::clearKeys() {
    held_.clear();
    hostShift_ = hostCtrl_ = hostAlt_ = false;
    clear_();
}
