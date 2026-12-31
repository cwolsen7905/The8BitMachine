# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).
Releases are tagged on the `main` branch; active development happens on `dev`.

---

## [0.36.0] - 2026-12-30

### Added
- **Three more machines**: Commodore VIC-20, Commodore PET (BASIC 2 or 4) and Apple II+
- **Find ROMs**: choose a folder and every machine with a complete ROM set there is filled in. ROMs are recognised by content, not name
- **Joystick** from the arrow keys and Option/Alt, or a game controller
- **Run a `.prg`** on the C64, VIC-20 and PET from the File menu or by dropping it on the window
- **Sound** for the VIC-20, the Apple speaker and the Spectrum beeper
- **C64 sprites**, collisions, every bitmap and text mode, bad lines and video banks
- **Apple** lo-res and colour hi-res, 80-column text, the language card and 128 KB of RAM on the IIe
- **Scanlines** in the View menu
- **Command-line launch**: `--machine`, `--view` and a file to mount or run
- **Undocumented NMOS opcodes**, and the 65C02's RMB, SMB, BBR and BBS
- **Tests**: `unit_tests` and a windowless `boot_shot`, built with `-DT8BM_BUILD_TESTS=ON`
- **UI redesign, phase 1: theme and fonts** — new `ui::Theme` (`src/gui/ui/Theme.h/.cpp`) holds every colour the app uses and installs a dark theme into `ImGuiStyle`; `ui::setAccent()` switches the accent colour per machine (C64 light blue, Spectrum yellow, Apple II green, amber for custom builds) and is called from `rewirePeripherals()` and File → New Machine. Bundled fonts under `assets/fonts/` — Chakra Petch for UI text and IBM Plex Mono for registers, hex and disassembly — both SIL Open Font License 1.1 with their notices alongside; rasterised at the framebuffer scale so HiDPI stays crisp, falling back to ImGui's built-in font if the files are missing
- **`ui::Widgets`** (`src/gui/ui/Widgets.h`) — shared helpers: one hex formatter (`hex8` / `hex16`), semantic text (`TextOk` / `TextWarn` / `TextErr` / `TextMuted`), `StatusText`, `SectionHeader`, `FlagBit` / `ModeBit` indicators, `StatusDot`, and `PushMono`. Every panel in `Application*.cpp` and every device `drawPanel()` (CIA, SID, VIC, Disk II) now draws through these instead of literal `ImVec4` colours; the disassembler, memory viewer, CPU state and terminal use the monospace face
- **UI redesign, phase 2: shell** — new `src/gui/Application_Shell.cpp`. A **toolbar** under the menu bar shows the active machine (accent dot, name, CPU) and carries Power (F8), Run / Pause (F5 / F6, one button that flips with state), Step (F10), a speed combo, a Warp toggle on C64 machines, the keyboard-capture indicator, and a Fullscreen button. A **status bar** along the bottom shows effective MHz, cycle count, PC, run state and the mounted media; the stats text that used to sit in the menu bar is gone. The dock area now lives between the two bars (existing saved layouts reset once). **Fullscreen (F11 or Ctrl+Shift+F, also View → Fullscreen; macOS binds F11 to Show Desktop by default so Ctrl+Shift+F is the reliable key there)** switches to desktop fullscreen and draws only the screen, integer-scaled and centred; F11 again restores the chrome. **Keyboard capture now follows focus**: clicking the Screen panel captures, focusing any other panel releases, and **Ctrl+Shift+K** (also Emulator → Release Keyboard) releases explicitly — Escape now reaches the machine instead of releasing. Speed presets are one shared table used by both the toolbar and the Emulator → Speed menu
- **UI redesign, phase 3: Machines launch screen** — new `src/gui/Application_Machines.cpp`. A card per bundled preset with a thumbnail (the live framebuffer when that machine is running, otherwise a stand-in in the machine's own boot palette), the preset's spec line (wrapped to the lines that fit and ending in an ellipsis with the full text on hover), ROM readiness (`ROMs ready` / `Needs N ROMs`), and one button: **Power On** builds and runs the machine immediately when its ROM paths are known and the files exist, **Set up ROMs** opens the ROM picker, **Back to machine** returns to the running one. A **Design your own** card starts a blank machine and opens the designer. A **Recent** row lists the last six machine configs saved or loaded (missing files disabled, right-click to remove). The screen is always the first thing shown at launch (a restored machine appears on its card as "Running now"), and is reachable any time from the Machines button on the toolbar or File → Machines. **ROM paths are remembered per preset** (`ui.preset_roms` in the session file) so a machine set up once powers on with one click next time; the old single shared ROM path map is gone
- **Fixed: File → Load Machine Config did not rewire peripherals** — loading a preset config from the menu rebuilt the machine but skipped `rewirePeripherals()`, so the 1541 / Disk II never attached and the accent and machine name stayed stale; the session-restore path already did this. Both now share `loadMachineConfig()`, which also resets the screen texture and memory colours and records the file in Recent. File → New Machine and the Design your own card share `newMachine()`
- **UI redesign, phase 4: Desk mode** — new `src/gui/Application_Desk.cpp`. The nostalgia front: a monitor bezel around the live screen with a POWER / STANDBY light and Fit / 1x–4x integer scale buttons, and the machine's peripherals drawn as devices beside it — name, media kind, a BUSY activity light (1541 IEC state machine, Disk II motor), the mounted image with Eject / Swap, a dashed drop target when empty, and the Warp load toggle on the 1541 itself. **Drag-and-drop mounting**: a file dropped anywhere on the window mounts on the first peripheral whose extensions match. Click the glass to capture the keyboard. A **Desk / Panels** switch on the toolbar flips between the Desk and the dockable tool windows (Panels becomes the Command Center in a later phase); the mode and scale are persisted (`ui_mode`, `desk_scale`)
- **`IPeripheral` gains `mediaExtensions()`, `mediaKind()` and `activity()`** — the Peripherals menu's mount entries and file-dialog filters are now generated from `mediaExtensions()` instead of hard-coded per device (the Disk II previously offered `.d64` / `.t64`), and mount / eject / browse go through shared `mountDriveImage()` / `ejectMedia()` / `browseMedia()`
- **UI redesign, phase 5: Command Center** — new `src/gui/Application_CommandCenter.cpp` replaces every floating debug window with one fixed grid: Screen, a **Disassembly / Memory / Breaks** tabbed pane (breakpoints and watchpoints together; clicking a breakpoint jumps the Disassembly tab to it), a full-height **Machine** pane holding the designer, and **CPU**, **Chips** and **Log** along the bottom. The Chips pane hosts every chip and peripheral panel as a tab, with the C64 / Spectrum keyboard matrix as its own **Keyboard** tab instead of a collapsible section inside CIA1 / ULA. Two draggable splitters (left | Machine, top | bottom) and the selected tabs are persisted (`cc_split_x`, `cc_split_y`, `cc_debug_tab`). The toolbar's mode switch is now **Desk / Command Center**; View has Machines, Desk, Command Center, Monitor Scale and Fullscreen. The Machine and Debug menus that toggled windows, the per-chip panel toggles, and the Dear ImGui dockspace are gone (the `show_*` and `device_panels` session keys are no longer written)
- **`IHasPanel::drawPanel(title, open)` is now `drawPanelContent()`** — device panels draw their body only; the host decides where it lives. All nine implementers (VIC, SID, CIA, ULA, Apple II video and I/O, Disk II, 1541, Epyx) updated
- **Keyboard capture rule unified** — in both Desk and Command Center, clicking the screen image captures, clicking anywhere else releases, Ctrl+Shift+K releases explicitly
- **Desk monitor controls moved above the bezel** and the chosen scale is clamped to the largest whole multiple that fits the window (sizes that don't fit are dimmed with a tooltip), so the controls can never be pushed off-screen; **View → Monitor Scale** offers the same choice from any mode
- **UI redesign, phase 6: Machine pane** — the Command Center's Machine pane replaces the old Machine Designer window with two tabs. **Map**: the CPU picker; a to-scale 64 KB **address bar** (ROM amber, RAM grey, I/O blue, highest-priority entry on top, hover for range, click to select) beside the entry table, which keeps drag-to-reorder and click-to-edit addresses and now selects on click; and an **inspector** for the selected entry with chip type, range and size, bus priority, live status, the active-bank selector for a Switchable Region, and Move up / Move down / Remove. Contained devices collapse beneath. **Parts**: one list of everything mountable (the known chips, ROM file, Banked RAM, Switchable Region, Bank Controller) with the selected part's form beneath it, replacing the five stacked add-forms. Reset now asks for confirmation. The selected tab is persisted (`cc_machine_tab`)
- **Command Center bottom row reworked** — the CPU pane becomes an always-visible two-line **register strip** under the top row, and the Chips and Log panes merge into **one wide tabbed pane** with Log first, then every chip and peripheral panel and the keyboard matrix. Tab labels are shortened ("VIC-IIe", "Drive 8", "Epyx") with the full name on hover, and tabs that do not fit collapse into a **More** menu so none are unreachable. The status bar shows the last log line so a breakpoint message is never missed while another tab is open
- **UI redesign, phase 7: View → Reset Layout** restores the default Command Center splits, tabs and monitor scale

### Changed
- Machines run in real time whatever the display's refresh rate, and speeds are multiples of the machine's own clock. Before, a 120 Hz display ran everything twice as fast
- Pictures are drawn with each machine's real pixel shape
- The memory view and disassembler no longer trigger side effects in the chips they look at
- A bad or missing ROM is reported before the running machine is torn down

### Fixed
- **C64: 30719 BASIC bytes free instead of 38911**, because the debug port at `$F000` and misplaced RAM got in the way
- **C64: writes above `$9FFF` with a ROM banked out landed in low memory**
- **C64: a screen full of characters for two seconds at power-on**; it is blank, as on the real machine
- **C64: warp load never worked for disks.** It hooked the KERNAL's tape routine
- **C64: typed symbols came out wrong** on a modern keyboard
- **C64: a missing file loaded the first program on the disk** instead of reporting an error; `LOAD"$",8` now lists the directory
- **Interrupts**: IRQ is now a level and NMI an edge, as on the real chips
- **Apple: no disk could load**, because of errors in the disk encoding table
- **Apple: DOS 3.3 disks took a second to load each sector.** The drive now keeps turning for a second after it is switched off, as the real one does
- **Spectrum** ran at the wrong speed
- **Designer: removing a chip could freeze or crash the app** when the chip was holding the CPU or another part still used it
- **A damaged config or session file ended the app**; it now reports the problem
- **Windows: too much memory on the stack at launch**
- **macOS: the app needed Homebrew's SDL to start.** It now carries its own libraries
- Dashes, arrows and markers that showed as `?`; text touching the edges of Command Center panes; the register strip showing 6502 registers for a Z80

## [0.35.0] - 2026-07-24

### Added
- **Selectable SID chip revision (6581 / 8580)** — `SID6581::Model` with `setModel()` / `model()`; chosen from a "Chip" combo in the SID panel and persisted in the machine config as a root-level `sid_model` key. The key is written and read in both config shapes (the v2 preset block and the v1 device list) because in preset mode the SID lives inside `C64IOSpace` and never appears in the serialised device list. `reset()` deliberately preserves the model — it is a hardware property of the machine, not runtime state. `deviceName()` now reports the active revision
- **SID panel filter readout** — the Filter/Volume section now shows the cutoff register resolved to Hz for the active chip revision and the resonance nibble resolved to an effective Q, instead of only the raw register values
- **SID demo ROM: resonance and filter-mode sections** — `roms/6502/sid_demo.s` gains section 4 (fixed cutoff, resonance stepping 0→15, exercising the previously unstable high-Q range) and section 5 (fixed cutoff and resonance, cycling LP → BP → HP one scale pass each, so the BP and HP filter outputs are exercised — they had no coverage before)

### Fixed
- **SID hard sync did not reset the oscillator** — on a source wrap the sync path set the target's phase *increment* to zero, which stalled the target oscillator for one sample instead of restarting its waveform; real hard sync zeroes the target's phase accumulator. Sync now sets the phase to 0 via an explicit per-voice `syncReset` flag computed from the pre-advance phase snapshot, so all three voices see a consistent view regardless of iteration order. Verified by observing voice 3's accumulator through the `OSC3` (`$1B`) read-back register: enabling SYNC adds one guaranteed exact-zero phase reading per source wrap (measured 30 extra zeros against 27.3 predicted wraps)
- **SID filter cutoff used one wrong curve for both chip revisions** — the cutoff was computed as a straight line from 30 Hz to 12 kHz, which is roughly right for the 8580 but wrong for the 6581 in both range and shape. The 8580 now uses the exact linear relation reSID derives (`fc_hz = 12500·(fc+1)/2048`), and the 6581 uses a piecewise-linear approximation of the measured curve: ~220 Hz to ~7.5 kHz with the characteristic knee around `$300–$500`. The 6581 previously sounded far brighter than real hardware across the whole register range
- **SID resonance mapped to an arbitrary Q range** — damping was a linear ramp from 2.0 to 0.1 rather than the ladder the hardware implements. It now follows reSID's `1/Q ≈ ~res/8` (Q from 0.533 at `res=0` to 8 at `res=14`); at `res=15` the ones' complement is zero and Q is theoretically unlimited, so damping is floored at the `res=14` value to keep the state-variable filter from self-oscillating into the output clamp
- **SID noise LFSR reset seed** — power-on reset seeded the shift register with `0x7FFFF8`; reSID uses `0x7FFFFE`. The TEST-bit path keeps its distinct `0x7FFFFF` value, since holding TEST fills the register with ones — the two constants are now named (`kLfsrReset` / `kLfsrTestFill`) to record that the difference is intentional
- **Project version was stale** — `CMakeLists.txt` still declared `VERSION 0.33.3` (and the same string for both macOS bundle version keys) after the 0.34.0 release; all three are now bumped to 0.35.0 alongside the `README.md` "Current State" heading

## [0.34.0] - 2026-06-14

### Added
- **Apple Disk II drive** — `DiskII` device (`src/emulator/devices/DiskII.h/.cpp`) emulates the Apple Disk II controller (slot 6, `$C0E0–$C0EF`); mounts `.dsk`/`.do` 140 KB (35 × 16 × 256) DOS 3.3 ordered images; tracks are pre-encoded into 6-and-2 GCR nibble streams on mount using the standard DOS 3.3 physical→logical sector interleave `{0,7,14,6,13,5,12,4,11,3,10,2,9,1,8,15}`; 4-phase stepper motor moves one half-track per adjacent phase activation; all 16 soft switches handled (phase on/off, motor on/off, drive select, Q6/Q7); nibbles served on `$C0EC` (Q6L) when motor is spinning; debug panel shows track, motor state, nibble position, and Q6/Q7; registered in the Apple IIe preset and accessible via the Peripherals menu
- **Z80 disassembly** — the Disassembler now has a dedicated Zilog Z80 path (`Disassembler::disassembleZ80`) selected automatically when the Z80 is the active CPU; previously Z80 code was decoded with the 6502 table and shown as garbage. Implemented with the systematic x/y/z/p/q opcode decomposition so the `CB`/`ED`/`DD`/`FD`/`DDCB`/`FDCB` prefixes are sized and named correctly (including `(IX+d)`/`(IY+d)` displacement operands, ED block instructions like `LDIR`/`CPDR`, and `RST`/`JR`/`JP`/`CALL` target resolution); `DisasmLine::bytes` widened to 4 to hold the longest Z80 encodings. Verified against 31 hand-checked opcode encodings
- **65C02 disassembly** — the Disassembler now decodes the WDC 65C02 (CMOS) instruction set when the 65C02 is the active CPU: two new addressing modes (`($zp)` zero-page indirect and `($abs,X)` absolute-indexed indirect) plus the CMOS-only opcodes (`BRA`, `STZ`, `TRB`/`TSB`, `INA`/`DEA`, `PHX`/`PHY`/`PLX`/`PLY`, `BIT #imm`, `BIT zp,X`/`abs,X`, and the `(zp)` forms of `ORA`/`AND`/`EOR`/`ADC`/`STA`/`LDA`/`CMP`/`SBC`); a `cmos` flag (default off) selects the overlay so NMOS 6502/6510/8502 disassembly is unchanged; `Application` passes the flag based on the active CPU's name

### Changed
- **User-visible error and confirmation dialogs** — load/mount failures now raise a modal error dialog (with the underlying reason) instead of only printing to the terminal pane, where they were easy to miss: ROM open/empty/too-small errors, cartridge mount failures, disk/tape mount failures, and per-peripheral session-restore remount failures all surface a popup; destructive actions now ask first — "New Machine" and the breakpoint/watchpoint "Clear All" buttons show a Yes/Cancel confirmation; generic `showError()` / `confirm()` / `drawModals()` helpers added to `Application`; "New Machine" also resets the disassembler view address to `$0000`
- **Terminal scrollback cap** — `termPrint()` now caps `termLines_` at 5000 entries (oldest trimmed) so a long-running session can't grow the buffer without bound
- **GUI decomposition** — the ~110-line `drawPeripheralsMenu()` is split into `drawPeripheralEntry()` (one peripheral's row), `mountDriveImage()` (mount + warp-trap arming), and `performWarpLoad()` (the KERNAL ILOAD handler, previously an inline lambda); the C64 warp-load zero-page addresses are now named constants in a `C64ZP` namespace. The two keyboard-matrix injectors share a new `drawKeyCell()` helper for the per-cell button styling and press/release detection instead of duplicating it
- **Shared Commodore text helpers** — the duplicated `cbmMatch()` wildcard matcher and `petsciiToAscii()` converter (previously copy-pasted into both `D64Image` and `T64Image`) are consolidated into a header-only `cbm` namespace (`src/emulator/devices/CBMText.h`); both parsers now share one implementation
- **6502 core readability** — the reset/IRQ/NMI/BRK vector addresses and the stack page are now named constants (`kVecReset`/`kVecIRQ`/`kVecNMI`/`kStackBase`) instead of repeated literals, and the eight `Bxx` branch instructions now share a single `doBranch(bool)` helper rather than eight copies of the same page-cross logic (no behavioural change)
- **Compiler warnings enabled on project sources** — `CMakeLists.txt` now builds the main target with `-Wall -Wextra` (GCC/Clang) or `/W4` (MSVC); vendored imgui/nfd keep their upstream defaults. `-Wno-missing-field-initializers` is set because several result structs deliberately rely on default member initializers
- **Generated ROM hygiene** — `roms/z80/hello.prg` is no longer tracked in git (it is assembled by the build and already covered by `.gitignore`, like every other generated ROM), so clean builds no longer show it as a spurious deletion

### Fixed
- **6502 decimal (BCD) mode** — `ADC`/`SBC` now honour the `D` flag and perform binary-coded-decimal arithmetic instead of always computing binary results; previously `SED`/`CLD` set the flag but it was never consulted, so any program using decimal mode produced wrong values. NMOS flag quirks are reproduced for the NMOS cores (6502/6510/8502: `Z`/`N`/`V` reflect the un-corrected intermediate), while the WDC 65C02 gets decimal-correct `Z`/`N` flags and the extra cycle real CMOS hardware takes
- **Disk/tape/ROM image loading robustness** — `D64Image::load()`, `T64Image::load()`, and `ROM::loadFromFile()` now check the result of the underlying `std::ifstream::read()` and fail cleanly (with an error message and cleared state) instead of silently reporting success on a truncated or unreadable file; `T64Image::getFile()` bounds check rewritten to `dataOffset > size() || dataSize > size() - dataOffset` so a malformed `dataOffset` can no longer overflow `uint32_t` and slip past the guard into an out-of-bounds read; the standard `.d64` size threshold is now a named constant
- **Dead/unused code flagged by the new warnings** — removed an unused `vec` computation in the Z80 IM 2 interrupt path (the vector is loaded via `rd16`), two never-called `readXY`/`writeXY` lambdas in the Z80 DD/FD CB handler, and unused `oldAtn`/`prevBusData` locals in `CIA6526`

---

## [0.33.3] - 2026-05-08

### Added
- **Full UI state persistence** — all panel open/closed flags (`showScreen_`, `showTerminal_`, `showCpuState_`, `showDisasm_`, `showMemView_`, `showBreakpoints_`, `showWatchpoints_`, `showDesigner_`), per-device and per-peripheral panel visibility, Disassembler/Memory Viewer follow-PC toggles, ROM edit toggle, breakpoints, and watchpoints are now saved to `last_session.json` on exit and restored on startup; `imgui_layout.ini` is also moved to the OS preferences directory alongside `last_session.json` so layout is consistent across working directories
- **Cross-platform build support** — replaced macOS-only `FileDialog.mm` (NSOpenPanel/ObjC++) with a single `FileDialog.cpp` backed by [nativefiledialog-extended](https://github.com/btzy/nativefiledialog-extended) v1.2.1 (fetched via CMake FetchContent); supports macOS (AppKit), Linux (GTK3/portal), and Windows (IFileOpenDialog) behind a uniform API; `OBJCXX` language no longer required; Linux prerequisites: `libsdl2-dev libsdl2-image-dev libgtk-3-dev`; Windows prerequisites: vcpkg `sdl2:x64-windows sdl2-image:x64-windows`
- **GitHub Actions release workflow** — `.github/workflows/release.yml`; triggers on `v*` tag pushes; matrix build across `macos-latest`, `ubuntu-latest`, and `windows-latest`; produces `the-8-bit-machine-<version>-macOS/Linux/Windows.zip` artifacts and automatically creates a GitHub Release with all three zips attached as public download assets; FetchContent and vcpkg packages cached per `CMakeLists.txt` hash; `workflow_dispatch` available for manual testing on any branch
- **Warp load** — when a disk or tape image is mounted on the 1541 drive for a C64 preset, file bytes are injected directly into RAM without touching the IEC bus; implemented as a `WarpLoadTrap` IBusDevice registered at the KERNAL ILOAD entry point (`$F533`); when active the trap fires a callback that reads the filename from KERNAL zero page (`$B7`/`$BB`/`$BC`), looks up the file in the mounted image (with PETSCII→ASCII conversion), copies data to the PRG load address, and sets `$90`/`$AC`–`$AF` so the KERNAL sees a clean successful load; the standard IEC serial path is completely untouched and continues to work when the trap is inactive; a `[Warp] Loaded …` line is printed to the terminal on success
- **T64 tape image support** — `T64Image` parser (`src/emulator/devices/T64Image.h/.cpp`); `Drive1541::mount()` accepts `.t64` files and routes file lookup through `T64Image`; drive panel shows tape name and a two-column file list when a `.t64` is mounted; `Mount .t64…` entry added to the Peripherals menu
- **Epyx FastLoad cartridge** — `EpyxFastLoad` (`src/emulator/devices/EpyxFastLoad.h/.cpp`) emulates the 8 KB ROM at `$8000–$9FFF` with capacitor-based enable/disable (512-cycle timeout); re-armed on CPU reset and on any read from `$8000–$9FFF` or IO1 (`$DE00–$DEFF`); IO2 (`$DF00–$DFFF`) always mirrors the last 256 bytes regardless of capacitor state; when ROM is disabled, reads fall through to RAM; `C64IOSpace` updated to call `triggerIO1Read()` / `readIO2()` for the relevant ranges; panel shows ROM path, enabled state, and remaining cycles; registered in `buildC64Preset` and exposed via `Machine::epyxFastLoad()` and the Peripherals menu
- **Disassembler label additions** — C64 preset now annotates `$0330` as `LOAD-Vec`, `$FFD5` as `LOAD`, and `$F533` as `ILOAD`
- **VS Code integration** — `.vscode/` directory with three config files: `c_cpp_properties.json` points IntelliSense at `build/compile_commands.json` for accurate include resolution; `tasks.json` provides cmake configure, build (default ⇧⌘B with `$gcc` problem matcher), and roms targets; `launch.json` launches the app via lldb with `cwd` set to `Resources/` so preset paths resolve correctly
- **`IIECDevice` interface** (`src/emulator/core/IIECDevice.h`) — `IECLines` struct (ATN/CLK/DATA booleans) + `setIECLines()` / `getIECLines()` pure virtuals; CIA6526 connects devices via `connectIEC()` and propagates bus state each cycle
- **CIA6526 IEC bus wiring** — CIA2 drives ATN (PA3), CLK (PA4), DATA (PA5) onto the IEC bus using correct open-collector polarity; `updateIECInputBits()` computes the wired-AND bus state and feeds CLK-in (PA6) and DATA-in (PA7) back into `$DD00` reads; `connectIEC()` / `disconnectAllIEC()` / `iecDriven()` added; `connectIEC()` guards against duplicate registration
- **`IPeripheral` interface** (`src/emulator/core/IPeripheral.h`) — `peripheralName()`, `mountedImage()`, `mount(path)`, `eject()`, `mountError()` pure virtuals; decouples the UI from concrete peripheral types
- **`D64Image`** (`src/emulator/devices/D64Image.h/.cpp`) — CBM .d64 disk image parser: 35-track geometry, sectors-per-track table (21/19/18/17 by group), directory at track 18, linked-sector chain reads, PETSCII→ASCII conversion, `firstPRG()` / `findPRG(name)`, `diskName()`, `freeBlocks()`
- **`Drive1541`** (`src/emulator/devices/Drive1541.h/.cpp`) — MOS 1541 disk drive implemented as a software CBM Serial (IEC) state machine; inherits `IIECDevice`, `IPeripheral`, `IHasPanel`; handles LISTEN/TALK/ATN command decode (LISTEN, TALK, UNLISTEN, secondary addresses), two-phase CLK bit transfer, LOAD `"*",8,1` workflow serving the first PRG from a mounted .d64; ImGui panel shows bus line state, transfer state, and mounted image
- **Peripherals menu** — "Peripherals" menu in the menu bar lists all wired peripherals for the active preset; each entry has a submenu with "Mount image…" (native file browser) and "Eject" actions; drive panel opened via "Show Panel"; present only when peripherals are registered
- **`rewirePeripherals(presetType)`** — extracted helper that registers peripherals and connects CIA2 IEC for the given preset; called after both UI-driven preset loads and session restores so the drive is always wired after a restart
- **`MachineConfigResult::presetType`** — `loadConfig()` now populates this field so session restore knows which preset type to rewire
- **`Machine::setNMICallback()`** — CIA2 `onIRQ` is now wired to the CPU NMI line via `Application::init()`; previously CIA2 interrupts had no path to the CPU

### Fixed
- **MSVC: `M_PI` undeclared** — replaced `M_PI` in `SID6581.cpp` with an inline literal; `M_PI` is a POSIX extension unavailable in MSVC without `_USE_MATH_DEFINES`
- **MSVC: unresolved `main` linker error** — added `SDL2::SDL2main` to link libraries and `WIN32` subsystem flag for Windows targets; SDL2 redefines `main` to `SDL_main` on Windows and requires `SDL2main` to supply the real entry point
- **Drive1541 IEC ATN acknowledge timing** — the drive previously asserted DATA synchronously on ATN falling edge, causing the KERNAL to detect a "device not present" error (~30 cycles later at `$ED44`) and abort before sending any command bytes; DATA is now held low through the ATN sequence and released only once the host signals ready-to-send
- **Drive1541 ATN sequencing** — added `AtnWaitClkLow` intermediate state; the drive now waits for CLK to be asserted before watching for a rising edge, preventing a stale CLK-high from triggering `AtnWaitClkHigh` prematurely
- **Drive1541 `SA_CLOSE` constant** — was `0xE0`, corrected to `0x70`; close-channel commands were never decoded
- **Drive1541 IEC DATA bit polarity** — `AtnReceiveBit` and `ListenReceiveBit` were sampling with inverted polarity; corrected to DATA HIGH = bit 1, DATA LOW = bit 0 in both receive and transmit paths
- **Drive1541 EOI detection** — listener now detects EOI by CLK staying HIGH for ≥ 200 cycles (talker hold time per IEC spec) rather than by DATA state; acknowledge pulse and release sequence revised to match ACPTR timing at `$ED55–$ED5D`
- **Drive1541 talker state machine** — `TalkStart` now drives CLK LOW to signal the drive has taken the talker role (exits the TKSA BMI spin-loop); `TalkEOI` holds CLK HIGH so ACPTR Timer B can detect the long hold; `TalkNormalReady`, `TalkSendBit`, `TalkHoldBit`, and `TalkBitSettle` separated into individual states with correct per-phase CLK/DATA transitions; removed `talkClkHigh_` phase flag
- **Drive1541 channel mirroring** — ch0 and ch1 are now mirrored for any channel name opened on either; previously only `"*"` opened on ch0 was mirrored, missing `LOAD"*",8,1` variants that open via secondary address 1
- **D64 directory block count** — file size in the directory entry was read from bytes 28–29 (`$1C–$1D`) instead of the correct 30–31 (`$1E–$1F`), showing wrong block counts in the drive panel
- **CIA2 IEC line polarity** — output bit 1 (written to PA3–PA5) drives the bus line LOW (open-collector); previously the polarity was inverted, causing the KERNAL to see asserted lines as released and vice-versa
- **CIA2 PA6/PA7 IEC readback** — `read($DD00)` now merges `iecInputBits_` (CLK-in / DATA-in from the wired-AND bus) with `pra_` output bits; previously always returned `pra_`, so the KERNAL could never see CLK or DATA from the drive
- **CIA2 PA6/PA7 input polarity** — PA6 and PA7 reflect the wired-AND bus state directly (bus CLK HIGH → PA6 = 1, bus DATA HIGH → PA7 = 1); an earlier pass had applied a 7406 inverter model to these inputs which was incorrect for this signal path
- **CIA2 ATN bus line recompute** — `updateIECInputBits()` previously read ATN from `iecDriven_.atn` (a stale snapshot of CIA's own output) rather than recomputing via `lineOut(3)`; now consistent with CLK and DATA computation
- **CIA6526 TOD halt/resume** — writing `TOD_HR` now halts the TOD clock; writing `TOD_10THS` restarts it; matches real 6526 behaviour that allows software to set the time atomically across the four registers
- **C64 `*` and `@` key mapping** — `SDLK_RIGHTBRACKET` (`]`) now maps to C64 `*`; `SDLK_LEFTBRACKET` (`[`) maps to C64 `@`; previously `*` was only reachable via the numpad multiply key, unavailable on most laptops
- **`keyMatrixTranspose` default changed to `false`** — Standard KERNAL is now the default; MEGA65 OpenROMs remain selectable via the radio button in the C64 preset dialog; preset JSON `key_matrix_transpose` field defaults to `false`
- **Peripheral registry not restored on session reload** — `loadConfig()` now calls `rewirePeripherals()` so drives and CIA2 IEC connections are re-established after restarting with a saved C64 session
- **CIA6526 keyboard matrix debugger panel formatting** — Matrix display now shows columns (c0–c7) on the left axis and bit positions (b0–b7) on the top axis with proper alignment; previously the transposed storage layout made key positions appear inverted on-screen

### Changed
- **Drive1541 IEC event log** — buffer expanded from 64 to 512 entries; line-state transitions during bit-transfer states are suppressed (except ATN changes) to reduce noise during a load
- **`.gitignore`** — `research/` directory added

---

## [0.31.0] - 2026-04-18

### Added
- **AppleIIIO soft-switch toggles** — Soft Switches section of the Apple IIe I/O panel replaced with interactive controls: TEXT/GRAPHICS radio buttons, LO-RES/HI-RES radio buttons (disabled in text mode), PAGE 1/PAGE 2 radio buttons, and a MIXED checkbox; each toggle calls `applySoftSwitch()` so the `AppleIIVideo` callbacks fire immediately and the screen updates in real time

### Changed
- **Code audit & cleanup** — comprehensive pass over the codebase for readability, stability, and extensibility:
  - `ROM::read/write` bounds check now compares `static_cast<size_t>(offset)` against `data_.size()` to avoid uint16_t truncation on ROMs larger than 64 KB
  - `drawMachineDesigner()` (~630 lines) split into 8 focused helpers (`drawDesignerCpuSection`, `drawDesignerDeviceTable`, `drawDesignerContainedDevices`, `drawDesignerAddDevice`, `drawDesignerLoadRom`, `drawDesignerAddBankedRam`, `drawDesignerAddSwitchableRegion`, `drawDesignerAddBankController`)
  - Preset builders (`buildC64Preset`, `buildAppleIIePreset`, `buildSpectrumPreset`) share a new `Machine::clearForPreset()` helper for the common teardown sequence
  - CIA6526 named constants extended: `ICR_SET_BIT`, `ICR_SOURCES`, `TOD_PM`, `TOD_HR_MASK`, `TOD_HR_WRITE_MASK`; all raw bit-mask literals in CIA6526.cpp replaced
  - Designer message fields changed from `std::string` with `rfind`-based color checks to a `DesignerMsg` struct with explicit `isErr` flag, eliminating fragile text-prefix matching
  - `size_t` underflow guard added in ROM load preview when a PRG file contains only the 2-byte header (now sets an explicit "File has no data" error)
  - `BankedMemory::statusLine()` now shows bytes instead of "0 KB" for banks smaller than 1024 bytes
  - `Application.h` Watchpoints section header comment added for consistency with surrounding groups
  - **SRP file split of Application** — `Application.cpp` (2195 lines) split into four focused implementation files; class definition and state remain in `Application.h` unchanged. New files: `Application_Debugger.cpp` (breakpoints, watchpoints, disassembler, memory viewer, region colour helper), `Application_Designer.cpp` (machine designer panel + 8 helpers + keyboard matrix injection), `Application_Presets.cpp` (preset driver table, preset dialog, preset builder). `Application.cpp` retains core lifecycle, event loop, render, terminal, and config I/O (~850 lines). Contributors can now navigate directly to the file matching the feature they want to change
  - **OCP preset registration** — eliminated two `if/else if` dispatch chains (`buildActivePreset`, `setDisasmLabels`) in favour of a `kPresetDrivers[]` table in `Application.cpp`. Each entry bundles the `presetType` key, a build lambda, and the preset's disasm label map. Adding a new machine now only requires implementing `Machine::buildXxxPreset()` and appending one entry to the table — no existing dispatch logic is touched. `PresetDriver` struct declared in `Application.h` so it is visible to contributors browsing the header
  - **ISP split of `IBusDevice`** — `drawPanel()` and the former `hasPanel()` bool removed from `IBusDevice`; extracted to a new `IHasPanel` pure interface (`src/emulator/core/IHasPanel.h`). Devices that expose a debug panel now inherit both `IBusDevice` and `IHasPanel` (CIA6526, SID6581, VIC6566, ULA, AppleIIVideo, AppleIIIO). `Machine::panelDevices()` uses `dynamic_cast<IHasPanel*>` to discover panel-capable devices; `PanelEntry` carries both `IBusDevice*` and `IHasPanel*` so call sites need no casts. New device authors only implement `IBusDevice` unless they also want a panel — no ImGui knowledge required otherwise

---

## [0.30.0] - 2026-04-18

### Added
- **Memory viewer region color-coding** — ROM regions shown with amber tint, I/O devices (CIA, VIC, SID, ULA, etc.) with blue tint, RAM uncolored; legend bar shows ROM / I/O / PC swatches; colors rebuilt automatically on preset load and New Machine
- **Memory viewer ROM edit toggle** — "ROM: Read-Only" / "ROM: Editable" button in the Memory Viewer toolbar; when editable, writes to ROM-mapped addresses patch the in-memory ROM data directly; resets to read-only on every preset load and New Machine
- **CIA "Fire Now" timer trigger** — Timer A and Timer B sections in the CIA panel each have a "Fire Now" button that immediately invokes the underflow handler: reloads the counter from the latch, sets ICR flags, and fires the IRQ if the mask allows it; useful for testing interrupt handlers without waiting for the timer to count down
- **SID per-voice mute** — Mute/Unmute button in each Voice section of the SID panel; muted voices are zeroed after waveform synthesis but before filter routing so the filter state is unaffected; header shows `[MUTED]` when active; toggle is thread-safe under the existing SID mutex
- **Disassembler labels** — known addresses shown as dim `; LABEL` annotations in the instruction column; labels also appear when an instruction's operand *references* a known address (e.g. `JSR $FFD2` shows `; CHROUT`, `BIT $C010` shows `; KBDSTRB`); resolved via a new `targetAddr`/`hasTarget` field in `DisasmLine` populated for ABS, ABX, ABY, IND, ZP, and REL modes; `$F000=CHAR_OUT` on all machines; C64 adds KERNAL jump table (`CHROUT`, `GETIN`, `CINT`, `IOINIT`, `RAMTAS`, `RESTOR`, `VECTOR`) and vectors (`RESET`, `IRQ`, `NMI`, `IRQ-Vec`, `NMI-Vec`); Spectrum adds `RESET`, `IRQ`, `NMI`, `BITMAP`, `ATTRS`; Apple IIe adds soft switches (`GRAPHICS`–`HIRES`, `PAGE1`/`PAGE2`, `KBD`, `KBDSTRB`) and vectors; cleared to CHAR_OUT-only on New Machine
- **Watchpoints** (Debug → Watchpoints) — dockable panel; add a memory address and choose Read, Write, or both; emulator halts and prints `[Watchpoint] $XXXX READ/WRITE` + CPU state to the terminal when the condition is met; `x` removes individual entries, Clear All removes all; duplicate addresses are rejected; implemented via a `Bus::onAccess` callback (fires after every matched read/write, excluded from open-bus and CHAR_OUT)
- **Breakpoints panel** (Debug menu) — dockable panel listing all active breakpoints sorted by address; click any entry to navigate the Disassembler to that address; `x` button removes individual breakpoints; "Clear All" removes all at once; hex input field + Add button (or Enter) sets a breakpoint by address without scrolling the Disassembler
- **Apple IIe preset** — `presets/apple2e.json`; ROM picker loads a 12 KB, 16 KB, or 32 KB Apple IIe ROM image; mounts 48 KB RAM at `$0000–$BFFF`, `AppleIIIO` at `$C000–$C0FF`, ROM at `$C000–$FFFF`; switches CPU to WDC 65C02; preset auto-sets ~1 MHz (17 030 cycles/frame)
- **`AppleIIVideo` device** — 280×192 green-phosphor framebuffer; text mode: 40×24 characters from embedded 128-character ROM with inverse and flash; hi-res mode: monochrome 280×192 pixel rendering; mixed mode: bottom 4 rows text, rest hi-res; soft switches `$C050–$C057` select graphics/text, page 1/2, lo-res/hi-res
- **`AppleIIIO` device** — keyboard latch at `$C000` (bit 7 = strobe), strobe clear at `$C010`, soft-switch activation on reads/writes `$C050–$C057`; `pressKey(ascii)` sets the latch with the strobe bit set
- **ROM `skipBytes` parameter** — `ROM::loadFromFile()` now accepts an optional byte-count to skip before reading; used by the Apple IIe preset to load the upper 16 KB of a 32 KB ROM image
- **Apple IIe ROM auto-detection** — `buildAppleIIePreset()` probes the file size: 12 KB → mount at `$D000–$FFFF`; 16 KB → `$C000–$FFFF`; 32 KB → skip first 16 KB, mount at `$C000–$FFFF`; ROM label shows the actual start address
- **Session persistence** — machine config is auto-saved to the OS user-data directory (`SDL_GetPrefPath`) on exit and auto-loaded on startup; last-used machine and ROM paths are restored without any manual save step
- **F10 auto-pause** — pressing Step (F10) or clicking the Step button while the emulator is running now pauses the emulator first, then steps one instruction
- **Author and copyright in About dialog** — About → The 8-Bit Machine now shows author name, email, and copyright year

### Fixed
- **Memory Viewer Follow PC cannot be unchecked** — `GotoAddrAndHighlight` was called every frame before `ImGui::Begin`, overwriting the scroll position before the checkbox click could register; moved inside the Begin block immediately before `DrawContents`
- **Screen not switching when loading a second preset** — `buildC64Preset()` never set `activeScreen_`, so switching from Apple IIe → C64 left the Apple II framebuffer displayed; `activeScreen_` is now set to the VIC framebuffer at the end of a successful C64 preset build
- **VIC panel ImGui ID conflict** — five colour-swatch `ColorButton` calls shared the same `"##c"` ID; each row now wraps with `PushID(regIdx)` / `PopID()` to give each button a unique identity and suppress the Dear ImGui assertion
- **Spectrum 48K config round-trip** — `loadConfig()` previously only handled the `"c64"` preset type and returned an error for `"spectrum48"`; preset type is now dispatched correctly so saved Spectrum configs reload properly
- **Contained Devices after device removal** — `unmountAt()` removed devices from the bus and from `dynamicDevices_` but not from `activeFixedDevices_`; removed devices now correctly disappear from the Contained Devices panel
- **Screen panel spurious scrollbar** — a `scale >= 1.0f` floor caused the framebuffer image to overflow the panel at certain window sizes; replaced with `SetNextWindowSizeConstraints` (native-resolution minimum) + `ImGuiWindowFlags_NoScrollbar` so the panel resizes cleanly without a scrollbar

---

## [0.29.0] - 2026-04-17

### Added
- **Application icon** — `assets/icon.png` loaded at startup via SDL2_image and set as the window icon; `assets/` directory copied next to the executable on each build
- **Keyboard matrix in device panels** — CIA6526 and ULA panels now each contain a collapsible "Keyboard Matrix" section; C64 8×8 clickable grid (with MEGA65/Standard transpose toggle) lives under the CIA1 panel, Spectrum 8×5 clickable grid under the ULA panel; standalone "Keyboard Matrix" debug window removed from the View menu
- **`ULA::keyState(row, bit)`** — non-destructive read of the ULA key matrix; used by the Spectrum keyboard matrix panel

### Fixed
- **ZX Spectrum frame IRQ looping** — `irqLine_` was never cleared after being taken, causing the Z80 to re-enter the ISR immediately after `EI`; line is now cleared on acknowledge (ULA holds /INT for 32 T-states; the ISR runs well within that window)
- **ZX Spectrum keyboard matrix wrong** — row and bit assignments were fully inverted vs real hardware; corrected to standard layout: row 0 (0xFEFE) = CS/Z/X/C/V through row 7 (0x7FFE) = SP/SS/M/N/B; arrow keys now map to Caps+5/6/7/8, Backspace to Caps+0, Alt to Symbol Shift
- **"ROM target" option shown for Spectrum preset** — the MEGA65/Standard keyboard transpose radio buttons appeared in the Spectrum preset dialog because the condition checked `!preset.roms.empty()`; now only shown when `preset.keyMatrixTranspose` is true (C64 only)
- **ULA key matrix comment wrong** — documented row/bit layout now matches real hardware

---

## [0.28.1] - 2026-04-17

### Fixed
- **Keyboard not working on custom/default machines** — `buildDefaultMap()` now calls `installCIA1KeyHandler(false)` so any machine built without a preset has a working CIA1 keyboard; previously `keyHandler_` was null and all key events were silently dropped
- **Keyboard Matrix debug panel showing no held keys** — `keyState(col, row)` reads were not accounting for `keyMatrixTranspose`; panel now swaps col/row when transpose is active, matching how the handler stores keys in CIA1
- **Extracted key handler installers** — CIA1 and ULA key mapping switch tables moved into `Machine::installCIA1KeyHandler(transpose)` and `Machine::installULAKeyHandler()` to eliminate duplication between preset builders

---

## [0.28.0] - 2026-04-17

### Added
- **Preset-owned keyboard routing** — each preset builder sets a `keyHandler_` lambda in `Machine`; `Machine::keyEvent(sym, pressed)` dispatches to the active machine's hardware; `Machine::clearKeys()` releases all held keys; C64 keyboard mapping (with transpose support) and Spectrum ULA mapping moved out of Application into their respective preset builders
- **`CIA6526::keyState(col, row)`** — non-destructive read of the CIA key matrix; used by the Keyboard Matrix debug panel to show held keys without Application tracking them separately
- **`CIA6526::clearAllKeys()`** — resets all matrix bits to 0xFF (all released)

### Changed
- `Application` keyboard event handler reduced to two lines — `machine_.keyEvent(sym, pressed)` for captured keys, `machine_.clearKeys()` on Escape; no longer contains any machine-specific key mapping
- Keyboard Matrix debug panel reads live CIA1 state via `keyState()` instead of maintaining a separate `pressedMatrixKeys_` set

### Removed
- `pressedMatrixKeys_` from `Application` — superseded by direct CIA1 state reads

---

## [0.27.0] - 2026-04-17

### Added
- **File → New Machine** — resets to a blank default address map (MOS 8502, VIC+SID+CIA1+CIA2 on bus, 64 KB RAM), clears any active preset, and stops the emulator
- **Preset-scoped device clocking** — `activeFixedDevices_` list populated by each preset builder; `clock()` and `reset()` only tick the devices relevant to the active preset (VIC/SID/CIA for C64, ULA for Spectrum), eliminating wasted cycles on inactive chips

### Fixed
- **Contained Devices showing wrong chips** — VIC, SID, and CIA chips no longer appear under "Contained Devices" in the Machine Designer when the Spectrum preset is active; `panelDevices()` now uses `activeFixedDevices_` instead of a hardcoded full list

---

## [0.26.0] - 2026-04-17

### Added
- **Zilog Z80 CPU** — complete documented instruction set: all unprefixed opcodes (structured x/y/z/p/q decode), CB prefix (RLC/RRC/RL/RR/SLA/SRA/SLL/SRL + BIT/RES/SET), ED prefix (block moves LDIR/LDDR/CPIR/CPDR/INI/IND/OUTI/OUTD, IN/OUT r,(C), SBC/ADC HL,rp, 16-bit LD (nn)/rp, NEG, RETN/RETI, IM 0/1/2, LD A/I/R, RLD/RRD), DD/FD prefix (IX/IY indexed, (IX+d)/(IY+d)), DDCB/FDCB indexed bit operations; interrupts IM 0/1/2 and NMI; EI delay (IRQ suppressed for one instruction after EI); port I/O via `setPortHandlers()` callbacks; selectable from the Machine Designer CPU dropdown
- **ZX Spectrum 48K preset** (`File → Load Preset → ZX Spectrum 48K`) — loads 16 KB ROM at `$0000–$3FFF`, maps 48 KB RAM at `$4000–$FFFF`, switches to Zilog Z80 CPU, wires ULA port I/O and frame interrupt
- **ULA device** — ZX Spectrum Uncommitted Logic Array: 352×272 RGBA framebuffer (48 px border each side); correct Spectrum pixel address decode and 8×8 attribute cell rendering; 16-colour palette (normal + bright); flash toggle every 16 frames; port `$FE` OUT sets border colour, IN returns 8-row keyboard matrix (active-low, upper address byte selects rows); frame IRQ every 69888 T-states (50 Hz at 3.5 MHz); ImGui panel shows border colour swatch, frame counter, and key matrix state; selectable in Machine Designer Add Device dropdown
- **Spectrum keyboard routing** — all 40 Spectrum keys mapped from SDL scancodes to ULA matrix (row 0–7, bit 0–4); Ctrl = Sym Shift; cursor keys generate Caps+digit combos; routing activates automatically when the ULA screen is the active display
- **Dynamic screen support** — `Machine::screenInfo()` returns the active framebuffer and dimensions regardless of preset; Application GPU texture recreated on dimension change so VIC (400×280) and ULA (352×272) screens both display correctly
- **`presets/spectrum48.json`** — Spectrum 48K preset JSON (3.5 MHz, single ROM slot)

### Changed
- Machine Designer CPU dropdown now includes **Zilog Z80** alongside MOS 8502, MOS 6510, and WDC 65C02
- `Machine::reset()` now also resets the ULA

---

## [0.25.0] - 2026-04-17

### Added
- **VIC color RAM** — 1 KB color RAM at `$D800–$DBFF` (4 bits per cell); initialized to `$0E` (light blue) on reset; CPU-accessible via `C64IOSpace`; each character cell reads its foreground color from color RAM during rendering
- **VIC X/Y scroll** — `XSCROLL` (`$D016` bits 0–2) and `YSCROLL` (`$D011` bits 0–2) shift the character grid by 0–7 pixels in each axis; matches real VIC-II fine-scroll behavior
- **JSON preset system** — bundled `presets/` folder scanned at startup via `scanPresets()`; File → Load Preset submenu populated dynamically from JSON files found next to the executable; preset JSON schema: `{ version, preset_type, name, description, cpu, cycles_per_frame, key_matrix_transpose, roms: [{key, label, description}] }`
- **`presets/c64.json`** — Commodore 64 preset definition; drives the generic ROM picker dialog; replaces the old hardcoded File → Presets → Commodore 64 menu item
- **Generic preset dialog** — single `drawPresetDialog()` handles any preset type; ROM paths collected via native file browser per `PresetRomEntry`; dispatches to `buildC64Preset()` (or future builders) by `preset_type`
- **C64IOSpace as Machine Designer device** — `C64IOSpace` is now a fixed `Machine` member wired into `deviceForId` / `idForDevice`; appears in the Add Device dropdown (`c64_io_space`) so custom machines can mount it manually
- **Machine Designer — Contained Devices section** — a second table below the bus entries lists chips embedded inside container devices (e.g. VIC/SID/CIA1/CIA2 inside `C64IOSpace`); derived via `IBusDevice::findSubDevice()` with live computed addresses
- **`IBusDevice::findSubDevice()`** — new virtual method returns the address sub-range where a given child device lives within its container; `C64IOSpace` implements this for all four sub-chips; used by `panelDevices()` and the Machine Designer panel
- **Emulator speed persistence** — `saveConfig(path, cyclesPerFrame)` writes `cycles_per_frame` to JSON; `loadConfig` returns it in `MachineConfigResult.cyclesPerFrame` and Application applies it; C64 preset auto-sets ~1 MHz (16 667 cycles/frame)
- **CMakeLists.txt preset copy** — POST_BUILD step copies `presets/` directory next to the executable so JSON files are always present in the build output

### Fixed
- **CIA6526 TOD latch** — `REG_TOD_10` was returning the live `tod10_` counter instead of the frozen `todLatch10_`; reading `$0B` (HR) now correctly latches all TOD registers until `$08` (10THS) is read, matching real hardware behavior
- **Machine Designer address labels** — panel labels were built from the stale stored label string; `panelDevices()` now rebuilds labels from live `e.start` / `e.end` on every call so addresses always reflect the current bus wiring

### Changed
- **Machine Designer address validation UX** — invalid address values (Start > End, or non-hex) now stay visible in red after focus loss; the field pre-fills with the last bad value on re-entry so the user can correct it; Tab commits like Enter; the designer no longer resets the value to the previous good state on blur
- **`panelDevices()` label generation** — labels derived from live bus entry addresses plus `findSubDevice()` walk for chips inside container devices; no hardcoded address strings

---

## [0.24.0] - 2026-04-17

### Added
- **C64 preset** (`File → Presets → Commodore 64`) — dialog with three ROM file browse buttons (KERNAL, BASIC, CHAR); "Build C64 Machine" calls `Machine::buildC64Preset()` and prints result to Terminal
- **`C64IOSpace` device** — dispatches the `$D000–$DFFF` I/O window to VIC (`$000–$3FF`), SID (`$400–$7FF`), colour-RAM stub (`$800–$BFF`), CIA1 (`$C00–$CFF`), CIA2 (`$D00–$DFF`)
- **`Machine::buildC64Preset(kernalPath, basicPath, charPath)`** — mounts KERNAL/BASIC/CHAR ROMs, creates `C64IOSpace`, wires three `SwitchableRegion`s (`$A000`, `$D000`, `$E000`) with RAM/ROM/IO options, adds 64 KB catch-all RAM, connects the MOS 6510 `onIOWrite` callback with the full C64 LORAM/HIRAM/CHAREN banking truth table, switches CPU to 6510 and resets

---

## [0.23.0] - 2026-04-17

### Added
- **Per-device ImGui panels** — `IBusDevice` gains optional `hasPanel()` / `drawPanel(title, open)` virtual methods; devices opt in by overriding both
- **CIA6526 panel** — Timer A (counter, latch, CRA bits), Timer B (counter, latch, CRB bits + INMODE source), ICR flags/mask with green/grey bit indicators, TOD clock + alarm, Port A/B data and direction registers; opened from View menu per CIA instance
- **VIC6566 panel** — current raster line + compare value, ISR/IEN, border and four background colour swatches with VIC-II palette preview, CR1/CR2/MPTR with DEN/BM/ECM/MCM indicators
- **SID6581 panel** — all three voices (frequency, pulse width, waveform, A/D/S/R, GATE/SYNC/RING indicators), filter section (cutoff, resonance, LP/BP/HP mode, voice routing), master volume
- **View menu** — device panels listed dynamically under a separator; only devices with `hasPanel()` appear; each entry is a checkbox toggle; two CIAs show as separate entries with their bus labels

### Changed
- CIA1 section removed from CPU State panel; use the dedicated CIA panel instead (also fixes the destructive `read(REG_ICR)` bug where the UI was consuming IRQ flags every frame)

---

## [0.22.0] - 2026-04-17

### Changed
- **CIA6526 Timer B** — fully implemented; countdown at ϕ2 rate or Timer A underflow count (CRB bit 6 `INMODE`); underflow sets ICR bit 1, fires IRQ if unmasked; `ONESHOT` and `LOAD` bits behave identically to Timer A; TBHI write loads counter when timer is stopped
- **CIA6526 TOD clock** — BCD time-of-day with full carry chain (tenths→seconds→minutes→hours 1–12 + AM/PM); advances via `clock()` accumulator (default period 100 000 cycles ≈ 1 tenth/s at 1 MHz); reading `$0B` (HR) latches the entire TOD until `$08` (10THS) is read; writing with CRB bit 7 set writes the alarm instead of the time; alarm match fires ICR bit 2 and IRQ if unmasked
- `statusLine()` now shows both timers (TA/TB with RUN/STP) and live TOD HH:MM:SS.t am/pm
- CRB constants added: `CRB_START`, `CRB_ONESHOT`, `CRB_LOAD`, `CRB_INMODE`, `CRB_ALARM`
- `ICR_TOD` (bit 2) added to interrupt sources

---

## [0.21.0] - 2026-04-17

### Added
- **MOS 6510 CPU** — NMOS 6502 subclass with built-in 6-bit I/O port at `$00`/`$01`; selectable in Machine Designer CPU dropdown alongside MOS 8502 and WDC 65C02
  - `$00` — direction register (DDR): 1=output, 0=input per bit; power-on default `$2F`
  - `$01` — data register; power-on default `$37` (LORAM=1, HIRAM=1, CHAREN=1)
  - Reads/writes to `$00`/`$01` are intercepted before reaching the bus; all other accesses pass through normally
  - `onIOWrite(data, dir)` callback fires on every port write so a `BankController` or custom handler can switch `SwitchableRegion`s — the foundation for the C64 memory map
  - `CPU6502Base::busRead` / `busWrite` made `virtual` to enable the override; no other behaviour changed
- `Machine::cpu6510()` accessor for direct access to the 6510 I/O port from machine-preset code

### Changed
- Machine Designer CPU selector now lists "MOS 8502", "MOS 6510", and "WDC 65C02"

---

## [0.20.0] - 2026-04-17

### Added
- **SwitchableRegion device** (`src/emulator/devices/SwitchableRegion`) — proxy `IBusDevice` that forwards reads/writes to one of N registered child devices; `select(n)` swaps the active child at runtime; options can be any device type (RAM, ROM, I/O, open bus); `statusLine()` shows current bank and option label
- **BankController device** (`src/emulator/devices/BankController`) — 1-byte I/O register; `addMapping(value, region, bankIndex)` registers actions that fire when a value is written; a single write can switch multiple `SwitchableRegion`s simultaneously (e.g. C64 `$01` port); optional `onWrite` callback for machine-specific logic; `statusLine()` shows current value, region count, and mapping count
- **Machine Designer → Add Switchable Region** — Start/End address fields; "Add Switchable Region" button creates an empty proxy; tooltip explains wiring via config/preset; bank-selector dropdown appears live in the Status column for any `SwitchableRegion` on the bus
- **Machine Designer → Add Bank Controller** — Address field; "Add Bank Controller" button mounts the controller; tooltip explains mapping via config/preset
- `Machine::mountSwitchableRegion(start, end, label)` — creates and maps a `SwitchableRegion`
- `Machine::addRegionOption(region, dev, label)` — appends a child device option to a region
- `Machine::mountBankController(addr, label)` — creates and maps a `BankController`
- `Machine::addControllerMapping(ctrl, value, region, bankIndex)` — wires one mapping entry

---

## [0.19.0] - 2026-04-17

### Added
- **BankedMemory device** (`src/emulator/devices/BankedMemory`) — N equal banks of RAM mapped at one address window; `selectBank(n)` switches the visible bank; reads/writes go to the active bank; `statusLine()` shows current bank and size
- **BankSelectPort device** (`src/emulator/devices/BankSelectPort`) — single-byte I/O port companion to `BankedMemory`; CPU write selects the bank, read returns the current bank number
- **Machine Designer → Add Banked RAM** — Start, End, BankSel address, and Banks count fields; "Add Banked RAM" button mounts both devices in one step; success shown in green, errors in red
- `Machine::mountBankedMemory(primaryStart, primaryEnd, bankSelectAddr, numBanks)` — creates both devices, takes ownership via `dynamicDevices_`, maps them on the bus; returns `nullptr` on degenerate range
- Machine config save/load extended: `banked_ram` entries serialise with `num_banks` and `bank_select_addr` fields and are reconstructed via `mountBankedMemory` on load; `bank_select` entries are reconstructed automatically (not saved separately)

---

## [0.18.0] - 2026-04-17

### Added
- **ROM device** (`src/emulator/devices/ROM`) — read-only `IBusDevice`; writes silently ignored; reads beyond loaded data return `$FF`; `.prg` files have their 2-byte Commodore load-address header stripped automatically
- **Machine Designer → Load ROM File** — "Start" address field + "Browse..." button; file size determines the end address automatically (clamped to `$FFFF`); success shown in green, errors in red
- `Machine::mountROM(start, end, label, path)` — loads a file into a new `ROM`, takes ownership via `dynamicDevices_`, and maps it on the bus; returns `nullptr` on file error
- `Machine::unmountAt(busIndex)` — removes a bus entry and frees the dynamic device if no other entries reference it; replaces the previous `bus_.removeAt()` calls in the Machine Designer so ROM objects are properly released
- Machine config save/load extended: ROM entries serialise with a `"path"` field and are reloaded from file on config load
- `dynamicDevices_` (`vector<unique_ptr<IBusDevice>>`) added to `Machine` to own runtime-created devices

### Changed
- `Machine::resetAddressMap()` now clears `dynamicDevices_` in addition to the bus entries

---

## [0.17.0] - 2026-04-17

### Changed
- **Machine Designer panel** — fully interactive address-space editor replacing the previous read-only table
  - **Add Device** — dropdown of all known devices (VIC, SID, CIA1, CIA2, RAM, CHAR_OUT) with editable hex address fields; defaults auto-fill on selection change
  - **Remove** — per-row `×` button unmaps a device from the address space without destroying it
  - **Inline address editing** — click any Start or End cell to edit in place; Enter or focus-loss commits, Escape cancels
  - **Drag-to-reorder** — drag the `=` handle to change bus priority order; row highlights on hover during drag
  - **Sort by Address** — sorts entries by start address (stable sort preserving relative order of equal entries)
  - **Reset to Defaults** — clears the bus and rebuilds the standard default map
  - **Validation warnings** — red row tint for invalid ranges (Start > End), orange row tint for unreachable entries fully shadowed by a higher-priority entry, yellow text warning when no catch-all `$0000–$FFFF` entry is present; tooltip on drag handle explains the issue
- `Bus` — added `removeAt(index)`, `modifyAt(index, start, end)`, `moveEntry(from, to)`, `sortByAddress()`
- `Machine` — added `resetAddressMap()`, made `deviceForId()` / `idForDevice()` public for use by the designer panel

---

## [0.16.1] - 2026-04-17

### Added
- **SID filter routing** — Chamberlin state-variable filter (LP/BP/HP modes); `$D417` routes voices through the filter; `$D418` bits 4–6 select LP/BP/HP output mix; resonance applied as damping
- **Ring modulation** — `RING` control bit XORs the triangle fold bit with the modulator oscillator MSB; voice N modulated by voice (N+2)%3
- **Hard sync** — `SYNC` control bit resets target oscillator phase when source oscillator overflows; source routing matches real 6581 (`kSyncSrc[]`)
- **OSC3 / ENV3 readback** — `$D41B` and `$D41C` return live voice 3 oscillator and envelope values via `std::atomic<uint8_t>`
- **`roms/sid_playground.s`** — interactive SID synthesizer: keys QWERTYUI play notes C4–C5 on voice 1; VIC screen shows active key indicators and note name; border colour changes per note; loads at `$0800` to avoid screen RAM overlap
- **`roms/sid_demo.s`** updated to three sections: plain sawtooth+triangle → LP filter sweep (cutoff rises each note) → hard sync (V3 pulse at 1.5× melody) + ring mod (V2 triangle modulated by V1)

### Changed
- SID phase accumulator corrected to 24-bit (`& 0xFFFFFF`); fixes clicks/pops and off-pitch notes introduced in 0.16.0
- `generateSamples()` takes a register snapshot under mutex then synthesizes without holding the lock

---

## [0.16.0] - 2026-04-16

### Added
- **SID audio synthesis** — SDL audio device opened at 44100 Hz mono float32; SID6581 generates samples in the SDL audio callback
  - 32-bit phase accumulator per voice; SID PAL clock (985248 Hz) used for pitch accuracy
  - All four waveforms: triangle, sawtooth, pulse (12-bit pulse width), noise (23-bit LFSR with correct 6581 tap positions)
  - Full ADSR envelope per voice with datasheet-accurate attack/decay/release time tables (2 ms – 8 s); sustain level 0–15
  - Gate edge detection starts attack / triggers release
  - TEST bit resets oscillator phase and freezes LFSR
  - Master volume register (`$D418` bits 3–0) applied to final mix
  - Register snapshot at start of each buffer avoids holding mutex during synthesis

### Added (ROM)
- `roms/sid_demo.s` — two-voice SID demo: sawtooth melody (C major scale, up and down) on voice 1, triangle bass drone on voice 2; ADSR configured for a punchy melody attack with a held bass

### Changed
- `SID6581::write()` and `statusLine()` take a `std::mutex` lock to protect register state shared with the audio thread
- `Application::init()` now calls `SDL_INIT_AUDIO`; audio device closed in destructor

---

## [0.15.0] - 2026-04-16

### Added
- **SID6581 stub** (`$D400–$D7FF`) — all 29 MOS 6581/8580 registers modelled; writes stored, reads return `$FF` (write-only behaviour matches real hardware); read-only registers PotX/PotY return `$FF`, OSC3/ENV3 return `$00`
- `statusLine()` shows master volume, filter cutoff frequency, and voice 1 frequency word in the Machine Designer panel
- Config save/load recognises device id `"sid"`

---

## [0.14.0] - 2026-04-16

### Added
- **CIA1 keyboard matrix input** — SDL key events are translated to CIA1 column/row coordinates and forwarded to `CIA6526::setKey()`; 6502 programs can scan the matrix via PRA (column select) and PRB (row read) exactly as on real hardware
- **Keyboard capture focus model** — click the Screen panel to capture keyboard input; Escape releases capture; a green border overlay and "KEYBOARD ACTIVE" label indicate active capture
- **`roms/keyboard_test.s`** — CIA1 keyboard scanner ROM; scans all 8 columns using active-low column masks, edge-detects newly pressed keys with a PREV table in zero page, and prints `CcRr` + newline to the terminal for each key press

### Changed
- `CIA6526` keyboard matrix (`keyMatrix_[8]`) added — active-low 8×8 grid; `setKey(col, row, pressed)` sets/clears individual bits; `read(REG_PRB)` ANDs all selected column bytes for correct multi-key scanning
- `CIA6526::reset()` now clears `keyMatrix_` to `0xFF` (all keys released)

---

## [0.13.0] - 2026-04-16

### Added
- **VIC border colour** — framebuffer expanded to 400×280 (400×ACTIVE + 40px border each side); border region painted from `$D020` independently of the 320×200 active area
- **Character mode rendering** — 40×25 text mode; reads screen codes from screen RAM (default `$0400`), renders 8×8 glyphs using an embedded open clean-room font (`CharROM.h`); screen codes `$80–$FF` rendered in reverse video; foreground defaults to white (colour RAM `$D800` not yet implemented)
- **`CharROM.h`** — 256-entry 8×8 open bitmap font covering `@`, A–Z, 0–9, punctuation, and common graphics blocks; clean-room, no copyright concerns

### Changed
- `VIC6566::WIDTH/HEIGHT` now 400×280 (was 320×200); `ACTIVE_W/ACTIVE_H/BORDER_X/BORDER_Y` constants added
- Screen panel OpenGL texture automatically picks up new dimensions via `VIC6566::WIDTH/HEIGHT`

---

## [0.12.0] - 2026-04-16

### Changed
- **Memory Viewer** now uses `imgui_memory_editor` (single-header, from imgui_club) — click any byte to edit RAM live, built-in data preview and column options, PC highlighted in yellow, Follow PC toggle retained

---

## [0.11.0] - 2026-04-16

### Added
- **VIC6566 (MOS 6566/6567/8566) stub** — Video Interface Controller device (`$D000–$D3FF`)
  - Full 64-register file with correct read/write behaviour; collision and ISR registers clear on read
  - 320×200 RGBA framebuffer; cycle-accurate raster counter (65 cycles/line, 263 lines/frame NTSC)
  - Raster compare IRQ — fires when raster line matches `$D011`/`$D012` and IRQ is enabled (`$D01A`)
  - `renderFrame()` fills the active display area with the background colour (`$D021 & $0F`)
  - Power-on defaults: DEN=1, blue background, light-blue border — screen shows immediately without ROM setup
  - `statusLine()` shows current raster line, background colour, and DEN state in the Machine Designer panel
- **Screen panel** now displays the live VIC framebuffer via an OpenGL texture (nearest-neighbour scaled)
- VIC IRQ wired to the CPU IRQ line alongside CIA1

### Changed
- `Machine::buildDefaultMap()` registers VIC at `$D000–$D3FF` (before RAM in priority order)
- Machine config save/load recognises device id `"vic"`

### Planned (future revisions)
- Character-mode rendering (reads screen matrix from RAM, renders with embedded font)
- Border colour and border area in framebuffer
- Sprite rendering, bitmap mode, ECM/MCM text modes

---

## [0.10.0] - 2026-04-16

### Added
- **WDC 65C02 CPU** — second CPU implementation, selectable at runtime via the Machine Designer panel
  - All 27 CMOS opcode patches: BRA, STZ, TRB, TSB, INA, DEA, PHX, PHY, PLX, PLY, BIT immediate, zero-page indirect `($zp)`, absolute indexed indirect `($abs,X)`
  - JMP indirect page-wrap bug fixed (`nmosBug_ = false`)
- **`CPU6502Base`** — shared base class for all MOS 6502-family CPUs; `buildNMOSTable()` fills the 256-entry NMOS dispatch table; subclasses patch CMOS entries without duplication
- **CPU selector dropdown** in Machine Designer panel — switch between "MOS 8502" and "WDC 65C02" live; CPU resets on switch
- `Machine::selectCPU(name)` — switches the active CPU by name, resets it, and wires it to the bus
- Both CPUs are always connected to the bus; only the active one receives `clock()` / `reset()` calls from the Application

### Changed
- `Machine::cpu()` now returns `ICPU&` instead of `CPU8502&` — Application works through the interface for any CPU
- All direct register field accesses in Application (`cpu.PC`, `cpu.A`, etc.) replaced with ICPU getters (`getPC()`, `regA()`, …)
- Flag display in CPU State panel uses raw bit masks on `regP()` instead of `CPU8502::Flags` enum values

---

## [0.9.0] - 2026-04-16

### Added
- **Machine config save / load** (File → Save Machine Config / Load Machine Config) — persists the address-space wiring as a JSON file so machines can be recalled and shared
- `FileDialog::saveFile()` — native macOS NSSavePanel wrapper
- nlohmann/json v3.11.3 added as a CMake FetchContent dependency (header-only, fetched automatically)

### Config format (version 1)
```json
{ "version": 1, "cpu": "MOS 8502",
  "devices": [{ "id": "cia1", "label": "CIA1 $F100–$F1FF", "start": "F100", "end": "F1FF" }, …] }
```
Device IDs: `cia1`, `cia2`, `ram`, `char_out`.

---

## [0.8.0] - 2026-04-16

### Changed — Architecture pivot: general-purpose 8-bit machine designer

The project pivoted from a Commodore 128-specific emulator to a general-purpose
8-bit machine designer where you pick a CPU, add devices, and wire them into the
address space.

### Added
- `IBusDevice` interface — any peripheral implements `reset()`, `clock()`, `read(offset)`, `write(offset, value)`, and an optional `statusLine()` for the designer panel
- `ICPU` interface — any CPU implements `reset()`, `clock()`, `irq()`, `nmi()`, `complete()`, `stateString()`
- `Machine` class — owns all device instances and builds the default address map; exposes typed accessors for the UI
- **Machine Designer panel** (View → Machine Designer) — live table of all mounted devices showing address ranges and per-device status lines

### Changed
- `Bus` refactored from hardcoded CIA/RAM members to a priority-ordered `vector<DeviceEntry>`; first matching device wins on every read/write
- `CIA6526`, `Memory` now implement `IBusDevice` (`read`/`write` take `uint16_t offset`)
- `CPU8502` now implements `ICPU`
- `Application` uses `Machine` instead of bare `Bus` + `CPU8502` members
- Window title updated to reflect new app identity

---

## [0.7.0] - 2026-04-15

### Added
- **CIA1 (MOS 6526)** at `$F100–$F1FF` — Timer A with continuous/one-shot countdown, ICR interrupt mask and flags, data ports PRA/PRB; CIA1 IRQ wired to CPU IRQ line
- **CIA2 stub** at `$F200–$F2FF` — registers readable/writable, no side effects
- CIA1 Timer A counter, CRA, and ICR displayed live in the CPU State panel
- **Breakpoints** — click any disassembler row to toggle; run loop halts automatically when PC hits a breakpoint
- **Configurable clock speed** — Emulator → Speed presets: ~60 kHz (debug), ~500 kHz, ~1 MHz, ~2 MHz; effective MHz shown in the menu bar status line
- `Bus::clock()` — ticks all bus-attached devices once per emulated cycle
- Decoded address bus with reserved I/O ranges (`$F000–$FBFF`)

### Fixed
- IRQ fires only once bug — `setFlag(I, true)` was called before `stackPush(P)`, so RTI restored I=1 and blocked all subsequent IRQs; fixed by pushing P first (with original I=0) then setting I
- F10 now steps a full instruction rather than a single clock tick
- F-key shortcuts (F5/F6/F8/F10) now work regardless of ImGui keyboard focus

### Added — ROM tooling
- `roms/test.s` — CIA1 Timer A interrupt demo: patches the IRQ vector at runtime, starts Timer A, prints `CIA1 TIMER`, then streams `*` lines from the IRQ handler at ~5 Hz (at 60 kHz debug speed)
- `build.sh` assembles all `roms/*.s` files via ca65/ld65 before building

---

## [0.1.0] - 2026-04-14  *(initial commit)*

### Added
- MOS 8502 CPU — all 56 legal opcodes, all 13 addressing modes, cycle-accurate timing
- IRQ, NMI, BRK / RTI with correct flag and stack handling
- NMOS 6502 indirect JMP page-wrap bug reproduced
- Illegal opcodes mapped to extended NOP
- SDL2 + Dear ImGui (docking branch v1.91.6) GUI with dockable panels
- Screen panel (320×200 placeholder canvas)
- Terminal panel — green-on-black scrollable log, command input
- CPU State panel — live register and flag display, cycle counter
- Disassembler panel — live disassembly, Follow PC, Go To address, current instruction highlight
- Memory Viewer panel — 16-column hex+ASCII grid, full 64 KB scrollable via `ImGuiListClipper`, PC highlighted
- ROM loading (File → Load ROM) — native macOS file dialog, raw `.bin` and Commodore `.prg` support
- CHAR_OUT port at `$F000` — CPU writes routed to Terminal panel (line-buffered, flushed on LF)
- 64 KB flat RAM with reset vector pointing to NOP stub at `$0200`
- CMake build system; Dear ImGui fetched automatically via `FetchContent`
- macOS `NSOpenPanel` file dialog (`FileDialog.mm`)
