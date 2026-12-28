# The 8-Bit Machine

<p align="center">
  <img src="assets/icon.png" width="160" alt="The 8-Bit Machine logo">
</p>

A general-purpose **8-bit machine designer** written in C++17.

Design your own 8-bit computer: pick a CPU architecture, add components (RAM, timers, I/O ports, …), and wire them into the address space — all at runtime, with a live debugger watching every cycle.

The architecture is intentionally extensible: new CPUs and bus devices are defined by implementing a simple interface (`ICPU` / `IBusDevice`), so the community can contribute new chips without touching the core.

Six machines are bundled: the **Commodore 64**, **VIC-20**, **Commodore PET**, **ZX Spectrum 48K**, **Apple II+** and **Apple IIe**. ROM images are not included; you supply your own, and the app can find them in a folder for you.

---

## Current State  (v0.35.0)

### Machine Designer
- **`IBusDevice` interface** — any chip or peripheral implements `reset()`, `clock()`, `read(offset)`, `write(offset, value)`, and `statusLine()` for the designer panel. Devices that expose an ImGui debug panel also implement the separate **`IHasPanel`** interface (`drawPanelContent()`), keeping UI knowledge out of the core device contract
- **`ICPU` interface** — any CPU implements `reset()`, `clock()`, `irq()`, `nmi()`, `complete()`, `stateString()`
- **Dynamic address-space map** — devices are registered with `bus.addDevice(start, end, device)` in priority order; unmatched reads return `$FF` (open bus)
- **Machine class** — owns device instances, builds the default address map, exposes typed accessors for the UI
- **Machine pane** (Command Center → Map / Parts) — interactive address map with a to-scale bar, editable entry table, and inspector; add parts from one list; validation highlights unreachable entries (orange), invalid ranges (red), and missing catch-all (yellow warning)

### CPU  (selectable)

**MOS 6502**, **MOS 6510**, **MOS 8502** (the blank machine's default), **WDC 65C02**, and **Zilog Z80** — all selectable live in the Machine Designer panel.

Shared (`CPU6502Base`):
- All 56 legal 6502 opcodes, all 13 addressing modes
- Decimal (BCD) mode for `ADC`/`SBC`, with NMOS flag quirks reproduced (CMOS core gets decimal-correct flags + the extra cycle)
- Cycle-accurate timing with page-cross and branch penalties
- Level-triggered IRQ and edge-triggered NMI, with the one-instruction delay after `CLI`, `SEI` and `PLP`
- BRK / RTI with correct flag handling
- All undocumented NMOS opcodes (6502, 6510 and 8502), which many C64 games rely on; the disassembler names them

MOS 8502 additions:
- NMOS indirect JMP page-wrap bug reproduced

WDC 65C02 additions:
- CMOS-only opcodes, including RMB, SMB, BBR and BBS: BRA, STZ, TRB, TSB, INA, DEA, PHX, PHY, PLX, PLY, BIT immediate
- Zero-page indirect `($zp)` and absolute indexed indirect `($abs,X)` addressing modes
- JMP indirect page-wrap bug fixed

Zilog Z80:
- Full register set: main (AF, BC, DE, HL) + alternate (AF′ BC′ DE′ HL′), IX, IY, I, R, SP, PC
- All unprefixed opcodes + prefix groups CB, ED, DD (IX), FD (IY), DDCB, FDCB
- Structured decode (x/y/z/p/q bit fields) covering every documented opcode
- Block transfers: LDIR, LDDR, CPIR, CPDR, INIR, INDR, OTIR, OTDR
- Interrupt modes IM 0 / IM 1 / IM 2; EI delay (one instruction after EI before IRQ is taken)
- NMI edge-triggered at `$0066`; RETN restores IFF1 from IFF2
- Port I/O callbacks: `setPortHandlers(read, write)` for IN/OUT routing

### The app
- **Machines screen**: one card per bundled machine, with a **Power On** button once its ROMs are set up, a **Design your own** card, and your recent machine configs. It opens at launch; the Machines button brings it back
- **Find ROMs**: choose a folder and the app fills in every machine it can find a complete ROM set for. Files are recognised by content (CRC-32), so their names don't matter
- **Desk**: the machine's screen in a monitor, its drives and cartridge slot beside it. Drop a `.d64`, `.t64`, `.dsk`, `.do` or `.bin` onto the window to mount it
- **Command Center**: builder and debugger in one fixed grid. Screen; Disassembly, Memory and Breaks tabs; the address map and parts; a register strip; the log and a panel for every chip
- **Run a program**: File → Run Program, or drop a `.prg` onto the window, on the C64, VIC-20 and PET
- **Joystick**: pick a port in the toolbar (C64, VIC-20, Spectrum, Apple). The arrow keys steer and Option/Alt fires; a game controller works too
- **Speed**: from 1/16 to 4 times the machine's own clock. Normal is real time, whatever your display's refresh rate
- **Scanlines** (View menu) and a **fullscreen** view with only the picture (F11, or Ctrl+Shift+F)
- **Keyboard**: click the screen to type into the machine, click elsewhere or press Ctrl+Shift+K to stop. Keys are matched by the character they type, so symbols come out right on the Commodore machines. Page Up is RESTORE and Alt is the Commodore key
- **Debugger**: disassembler for the active CPU with labels and undocumented opcodes, breakpoints, read and write watchpoints, a hex editor, and an instruction step. Looking at memory never disturbs a chip's registers
- **Address map editor**: change ranges in place, drag to reorder, and get warnings for unreachable, invalid or missing entries
- **Machine configs** save and load as JSON; the last session is restored at launch

### Machines

| Machine | Picture | Sound | Storage | ROMs you need |
|---|---|---|---|---|
| Commodore 64 | VIC-II: every text and bitmap mode, sprites, collisions, raster interrupts, bad lines | SID 6581 or 8580 | 1541 drive (`.d64`, `.t64`), Epyx FastLoad cartridge, `.prg` | KERNAL, BASIC, character |
| VIC-20 (5 KB) | VIC 6560 | three tone voices and noise | `.prg` | KERNAL, BASIC, character |
| Commodore PET (32 KB, 40 columns) | green screen | none | `.prg` | matching KERNAL, BASIC and editor (BASIC 2 or 4), character |
| ZX Spectrum 48K | ULA with flash and border effects | beeper | none yet | 16 KB ROM |
| Apple II+ (64 KB) | text, lo-res, hi-res colour | speaker | Disk II (`.dsk`, `.do`) | 12 KB, or 20 KB with the Disk II ROM |
| Apple IIe (128 KB) | the same, plus 80-column text | speaker | Disk II (`.dsk`, `.do`) | 16 KB, or 32 KB with the Disk II ROM |

Known limits:
- Timing is NTSC for the Commodore and Apple machines
- C64 fast loaders that run their own code inside the 1541 don't work: the drive is emulated at the level of its serial bus, not its processor
- **Warp load** makes C64 disk loads instant, and needs the stock Commodore KERNAL
- Apple disks need a ROM image that includes the Disk II boot ROM. Double hi-res is not supported
- The VIC-20 has no disk drive or memory expansion, and the PET has no tape or disk

### Emulator core
- **Chips**: VIC-II, VIC 6560, SID 6581/8580, CIA 6526, VIA 6522, PIA 6520, ULA, Disk II, and the Apple II video and I/O circuits
- **Banking**: `SwitchableRegion`, `BankedMemory` and `BankController` cover the C64 and custom designs; writes under a ROM reach the RAM below it
- **CHAR_OUT port at `$F000`** on a blank machine: bytes written here appear in the log
- **Sound** from every machine is mixed at 44.1 kHz

### ROM development
- `roms/test.s` — CIA1 Timer A interrupt demo: patches the IRQ vector at runtime, programs CIA1 Timer A to fire ~5× per second (at 60 kHz debug speed), then spins in a loop while the IRQ handler writes `*` + newline to the terminal on every timer tick
- `roms/sid_demo.s` — SID audio demo: three sections (plain voices → LP filter sweep → hard sync + ring mod), two-voice C major scale; load and press F5 to hear audio
- `roms/keyboard_test.s` — CIA1 keyboard matrix scanner: scans all 8 columns each frame, prints `CcRr` + newline per key press to the terminal
- `roms/sid_playground.s` — Interactive SID synthesizer: keys QWERTYUI play notes C4–C5, VIC screen shows active note and key indicators, border colour changes per note; load and press F5, click Screen panel, then play
- `build.sh` assembles all `roms/*.s` files via ca65/ld65 before building the C++ emulator

---

## Prerequisites

### macOS

| Tool | Install |
|------|---------|
| CMake ≥ 3.20 | `brew install cmake` |
| SDL2 | `brew install sdl2` |
| SDL2_image | `brew install sdl2_image` |
| cc65 (ca65/ld65) | `brew install cc65` *(optional — only for ROM assembly)* |
| C++17 compiler | `xcode-select --install` |

### Linux (Debian/Ubuntu)

```bash
sudo apt install cmake build-essential libsdl2-dev libsdl2-image-dev libgtk-3-dev
# optional — only needed to rebuild 6502 ROM sources:
sudo apt install cc65
```

GTK3 (`libgtk-3-dev`) is required by nativefiledialog-extended for the native file-open/save dialogs.

### Windows

Install prerequisites via [vcpkg](https://vcpkg.io) or [Chocolatey](https://chocolatey.org):

```powershell
# vcpkg (recommended)
vcpkg install sdl2 sdl2-image
# then configure CMake with -DCMAKE_TOOLCHAIN_FILE=<vcpkg root>/scripts/buildsystems/vcpkg.cmake
```

Dear ImGui, nlohmann/json, and nativefiledialog-extended are fetched automatically by CMake — no manual install needed.

cc65 is only needed to rebuild the 6502 assembly ROMs from source. The build skips the assembly step with a warning if cc65 is not found.

---

## Building

### macOS / Linux

```bash
./build.sh             # Debug build (default)
./build.sh Release     # Release build
```

Or manually:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
```

### Windows

```powershell
cmake -B build -DCMAKE_BUILD_TYPE=Debug -DCMAKE_TOOLCHAIN_FILE=<vcpkg root>/scripts/buildsystems/vcpkg.cmake
cmake --build build --parallel
```

The binary is placed at `build/the-8-bit-machine` (or `build\Debug\the-8-bit-machine.exe` on Windows).

---

## Running

```bash
./build/the-8-bit-machine
```

You can go straight to a machine whose ROMs are already set up, and hand it a disk or program:

```bash
./build/the-8-bit-machine --machine c64 game.d64
./build/the-8-bit-machine --machine vic20 --view command-center demo.prg
```

Machine names are `c64`, `vic20`, `pet`, `spectrum48`, `apple2plus` and `apple2e`.

## Tests

```bash
cmake -B build -DT8BM_BUILD_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

The UI layout is saved to `imgui_layout.ini` so panel positions persist between sessions.

---

## Keyboard Shortcuts

| Key | Action |
|-----|--------|
| F5  | Run emulator |
| F6  | Pause emulator |
| F8  | Reset (reloads reset vector, clears registers) |
| F10 | Step one instruction |
| F11 / Ctrl+Shift+F | Toggle fullscreen (screen only). Use Ctrl+Shift+F on macOS, where F11 is Show Desktop by default |
| Ctrl+Shift+K | Release the keyboard back to the UI |

---

## Project Structure

```
the-8-bit-machine/
├── CMakeLists.txt    CMake build; cmake --build build --target roms assembles all ROMs
├── build.sh          One-shot script: assemble ROMs then build the emulator
├── roms/             6502 assembly source (.s) and linker configs (.cfg)
└── src/
    ├── main.cpp
    ├── gui/          Application window, ImGui panels, file dialogs
    └── emulator/
        ├── core/     Bus router, Machine owner, IBusDevice / ICPU interfaces
        ├── cpu/      6502-family CPU implementations + disassembler
        └── devices/  Chip implementations (CIA, SID, VIC, RAM, …)
```

### How the address space works

`Bus` holds a priority-ordered list of `DeviceEntry` records (`start`, `end`, `IBusDevice*`, `label`).  On every read or write the bus walks the list and delegates to the first matching device, passing `addr - entry.start` as the offset.  On a blank machine the CHAR_OUT port (`$F000`) is intercepted before the list walk.

Device instances are owned by `Machine`.  The default map is:

| Priority | Range | Device |
|----------|-------|--------|
| 1 | `$D000–$D3FF` | VIC-IIe (MOS 6566) |
| 2 | `$F100–$F1FF` | CIA1 (MOS 6526) |
| 3 | `$F200–$F2FF` | CIA2 (MOS 6526) |
| 4 | `$F000` | CHAR_OUT debug port |
| 5 | `$0000–$FFFF` | 64 KB RAM (catch-all) |

### Adding a new device

1. Create a class that inherits `IBusDevice`.
2. Override `deviceName()`, `reset()`, `read()`, `write()`, and optionally `clock()` / `statusLine()`.
3. Instantiate it in `Machine` (or anywhere with stable lifetime) and call `bus.addDevice(start, end, &myDevice, "label")` before the RAM catch-all entry.

### Adding a new CPU

1. Create a class that inherits `ICPU`.
2. Override all pure-virtual methods.
3. Inject the bus with `connectBus(&bus)` and pass IRQ/NMI signals from CIA / other sources.

---

## Dependencies

| Library | Version | Source |
|---------|---------|--------|
| [SDL2](https://libsdl.org) | ≥ 2.0.22 | System package manager |
| [SDL2_image](https://wiki.libsdl.org/SDL2_image) | ≥ 2.0 | System package manager |
| [Dear ImGui](https://github.com/ocornut/imgui) | v1.91.6-docking | CMake FetchContent |
| [nativefiledialog-extended](https://github.com/btzy/nativefiledialog-extended) | v1.2.1 | CMake FetchContent |
| OpenGL | 3.3 core | System |
| [nlohmann/json](https://github.com/nlohmann/json) | v3.11.3 | CMake FetchContent |
| [Chakra Petch](https://github.com/cadsondemak/chakra-petch) | OFL 1.1 | Bundled in `assets/fonts/` |
| [IBM Plex Mono](https://github.com/IBM/plex) | OFL 1.1 | Bundled in `assets/fonts/` |
| [cc65](https://cc65.github.io) (ca65/ld65) | ≥ 2.19 | System package manager (optional) |
