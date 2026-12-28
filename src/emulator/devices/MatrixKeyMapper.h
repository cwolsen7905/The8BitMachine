#pragma once

#include "emulator/core/IKeyMapper.h"

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

// ---------------------------------------------------------------------------
// MatrixKeyMapper — symbolic keyboard mapping for any machine that scans a
// key matrix.
//
// The machine's keyboard is described as a grid of tokens, one per crossing:
//
//   "a"      a letter; the host's Shift passes through
//   "2\""    a key whose shifted (or symbol-shifted) legend is the second char
//   "RET"    a named key: RET DEL HOME STOP SPC CTRL CBM LSH RSH SYM RVS
//            CRSR_R CRSR_D F1 F3 F5 F7
//   ""       nothing at this crossing
//
// Pressing a key on the host types the *character* the host shows, whatever
// its position on the emulated keyboard: Shift+' types a quote on a C64 even
// though the C64 has it on Shift+2. The mapper presses or releases the
// emulated Shift as the character needs.
// ---------------------------------------------------------------------------
class MatrixKeyMapper : public IKeyMapper {
public:
    using Grid  = std::vector<std::vector<const char*>>;
    using SetFn = std::function<void(int row, int col, bool pressed)>;

    MatrixKeyMapper(const Grid& grid, SetFn set, std::function<void()> clear);

    void keyEvent(int sdlSym, bool pressed) override;
    void clearKeys() override;

    // Fired on Page Up: the Commodore RESTORE key, which is wired to NMI and
    // is not part of the matrix.
    std::function<void()> onRestore;

    static const Grid& c64();
    static const Grid& vic20();
    static const Grid& pet();
    static const Grid& spectrum();

private:
    struct Cell { int row = -1; int col = -1; bool valid() const { return row >= 0; } };
    enum class Shift { Off, On, Symbol };
    struct Held { int sym; Cell cell; Shift shift; };

    bool resolve(int sym, Cell& cell, Shift& shift) const;
    void apply();
    Cell named(const char* n) const;

    SetFn                 set_;
    std::function<void()> clear_;
    std::unordered_map<char, Cell>        plain_;
    std::unordered_map<char, Cell>        shifted_;
    std::unordered_map<std::string, Cell> named_;
    std::vector<Held>     held_;
    bool hostShift_ = false;
    bool hostCtrl_  = false;
    bool hostAlt_   = false;
};
