# UI/UX Redesign Plan

Status: **phases 1–7 implemented on `feature/ui-redesign`, under test** (2026-09-06)

Mockup: https://claude.ai/code/artifact/07ef787f-b033-4aa3-9b6c-718889e27cec

## Goal

Make the app feel like a machine you sit down at, not a debugger you
configure. The front door serves nostalgia: pick the computer you owned,
supply its ROMs once, and you are at the READY prompt in seconds. The
builder and debugger are one click away and never in the way.

Stay on Dear ImGui (docking branch). ImGui draws every widget from one
font atlas and one style table, so the layout renders identically on
Windows, Linux, and macOS. Only the native file dialog and the OS window
frame differ per host.

## Structure

One window, one shell, two modes.

- **Shell**: header (app name, active machine, Desk / Command Center
  switch, fullscreen), toolbar (Machines, Power, Run, Pause, Step,
  Reset, Speed, Warp, and in Command Center also Load ROM, Assemble,
  Save Machine, Layout), status bar (MHz, cycles, run state, mounted
  media). The shell is identical in both modes.
- **Machines**: the launch screen. A card per preset with ROM readiness
  and a Power On button, a Design Your Own card, and a Recent row of
  saved configs. Reached at any time from the toolbar.
- **Desk**: the nostalgia mode. Monitor bezel with the emulator screen,
  scanline and scale controls beneath it, and peripherals drawn as
  physical devices beside it (1541, Datasette, cartridge port, Disk II
  for the Apple, tape for the Spectrum) with drop zones and activity
  lights.
- **Command Center**: builder and debugger together in a fixed grid.
  Screen, Disassembly / Memory / Breaks tabs, CPU strip, chip tabs
  (VIC, SID, CIA1, CIA2, drives), Log with filters and command input,
  and a Machine pane holding the to-scale address map bar, the
  selected-entry inspector, and a Parts tab for adding chips. Nothing
  floats. The Layout menu offers a few presets, not free docking.
- **Fullscreen** (F11): hides everything but the screen from either
  mode, and restores it with the same key.

Keyboard capture is automatic when the screen has focus and released
with Ctrl+Shift+K, so Escape reaches the machine.

## Design principles

1. **The machine is always the subject.** The screen is the largest
   thing on the display in both modes.
2. **Primary actions are visible.** Toolbar and status bar, always.
   Menus remain for discoverability and shortcuts, never as the only
   path.
3. **One feedback channel per severity.** Toasts for transient success,
   inline text for field validation, a modal only for destructive
   confirmation. The Log records, it does not notify.
4. **Own the look.** One bundled UI face and one monospace face, a dark
   theme, an accent per machine (C64 light blue, Spectrum yellow, Apple
   II green, amber for custom), all colours in one header, hex through
   one formatter, shared widgets so chip panels stop hand-rolling
   colours.
5. **Everything persists.** Mode, layout preset, recent machines, ROM
   paths per preset, and every toggle are wired into session save/load
   in the same commit they are added.

## What replaces what

| Today | Becomes |
|---|---|
| File → Load Preset submenu + preset ROM dialog | Machines screen cards with inline ROM setup |
| File → New Machine | Design Your Own card |
| Emulator menu, F-keys only | Toolbar (menus and keys stay) |
| Screen panel, click to capture, Esc to release | Desk monitor / Command Center Screen pane, focus capture, Ctrl+Shift+K |
| Peripherals menu with nested Mount / Eject | Desk peripheral devices with drop zones |
| Machine Designer panel with five stacked add-forms | Command Center Machine pane: map bar, inspector, Parts tab |
| Disassembler, Breakpoints, Watchpoints, Memory Viewer windows | One tabbed pane: Disassembly / Memory / Breaks |
| CPU State window | CPU strip |
| Per-chip floating panels and keyboard matrix sections | Chip tabs pane; keyboard matrix as a tab there |
| Terminal | Log with filters and command input |
| View / Debug menus toggling windows | Layout presets |

## Phases

Each phase is small, ships on its own, and updates README, CHANGELOG,
and session persistence as it lands.

| Phase | Deliverable | Touches |
|---|---|---|
| 1 | Theme and fonts: `ui/Theme.h`, `ui/Widgets.h`, hex formatter, bundled OFL fonts; restyle existing panels in place | Application.cpp, device drawPanel() |
| 2 | Shell: header, toolbar, status bar; fullscreen toggle; focus-based keyboard capture | Application.cpp |
| 3 | Machines screen: preset cards, ROM readiness, per-preset ROM path memory, Recent row | Application_Presets.cpp, session JSON |
| 4 | Desk mode: monitor bezel, scale and scanline controls, peripheral devices with drag-and-drop mounting and activity lights | Application.cpp, IPeripheral |
| 5 | Command Center grid: fixed layout, tabbed Disassembly / Memory / Breaks pane, CPU strip, chip tabs, Log | Application_Debugger.cpp |
| 6 | Command Center Machine pane: map bar, inspector, Parts tab; remove the old designer | Application_Designer.cpp |
| 7 | Remove View / Debug window toggles and the old floating panels (landed with 5); View → Reset Layout restores default splits, tabs and monitor scale. Named layout presets dropped: the two draggable splitters cover the need | Application.cpp, session JSON |
| 8 | Assembler integration: bundled ca65 / ld65 and sjasmplus, Assemble action with error parsing, load-and-jump | new src/tools/ |
| 9 | Native assembler and Editor tab (6502 / 65C02 / Z80, ca65 and sjasmplus syntax); symbols feed the disassembler | new src/asm/ |

Phases 1–7 are implemented on `feature/ui-redesign` and merge to `dev`
together once testing is done; they ship as one release. Phases 8 and 9
are tracked here so the Command Center leaves room for an Editor tab,
but they are scheduled separately.

## Implementation notes

- Source layout: `Application_Shell.cpp` (toolbar, status bar,
  fullscreen), `Application_Machines.cpp`, `Application_Desk.cpp`,
  `Application_CommandCenter.cpp`; theme and widgets in `src/gui/ui/`.
- `IHasPanel::drawPanelContent()` draws a body only; the Command Center
  hosts it as a tab. `IPeripheral` gained `mediaExtensions()`,
  `mediaKind()` and `activity()`.
- Keyboard capture: click the screen image to capture, click anywhere
  else or Ctrl+Shift+K to release. Fullscreen is F11 or Ctrl+Shift+F
  (macOS owns F11 by default).
- Session keys added: `preset_roms`, `recent_configs`, `ui_mode`,
  `desk_scale`, `cc_split_x`, `cc_split_y`, `cc_debug_tab`,
  `cc_machine_tab`. The `show_*`, `device_panels` and
  `peripheral_panels` keys are no longer written.

## Out of scope for this plan

- Framework change (Qt, web front end).
- New machines or chips.
- Netplay, save states, or REU.

## Decisions

- **Fonts**: Chakra Petch (UI) and IBM Plex Mono (data), both SIL OFL
  1.1. Bundled under `assets/fonts/` with their OFL notices; OFL
  permits redistribution inside BSD-licensed software.
- **Scanlines**: wanted, but deferred out of phase 4. Tracked in
  TODO.md. Phase 4 ships pixel-sharp integer scaling only.
- **Machines card thumbnails**: rendered live from each machine's own
  boot screen, no static image assets.

## Testing status (2026-09-06, end of day)

Branch `feature/ui-redesign`, 12 commits ahead of `dev`, nothing merged.
Build is clean; last verified run was healthy (main thread idle in vsync).

**Verified by eye so far:** fonts crisp; toolbar, status bar, fullscreen
(Ctrl+Shift+F), keyboard capture; Machines screen incl. Apple IIe card
ellipsis; Desk incl. controls above the bezel and 2x fitting; Command
Center grid, splitters, tabs; Machine pane Map / Parts.

**Open issue — one freeze.** The app locked up once, the user believes
when they tried to run the emulator (Run button, F5, or Power On; screen
and mode not recorded). Not reproduced since. Next time it happens:

1. Leave it frozen. Do not force-quit.
2. In a terminal: `sample $(pgrep -f the-8-bit-machine.app/Contents/MacOS) 3 -file /tmp/t8bm-freeze.txt`
3. The main-thread call graph at the top of that file names the stuck
   line. A deadlock will show two threads in `pthread_mutex_lock` /
   `__psynch_mutexwait`; a spin will show one frame repeated.

Candidates to check if it reproduces: SID `mutex_` between the audio
callback and the SID chip tab (now drawn every frame in the Chips pane);
the emulator loop after `cyclesPerFrame_` restore; anything in
`updateScreenTexture()` being called twice per frame (Machines card and
Desk both call it).

**Layout decision to confirm tomorrow.** The user questioned whether the
three bottom panes (CPU, Chips, Log) should be one tabbed pane. Reasoning:
CPU registers and the Log are the two things you want in view while
stepping, so neither should be a tab; but the CPU pane held only six
registers, eight flags and a cycle count. Landed as: a two-line CPU strip
across the left area, then ONE wide tabbed pane (Log | chips | peripherals
| Keyboard) with the last log line mirrored in the status bar. Tabs that
overflow collapse into a More menu. If the user prefers Log always visible
beside the chips, split the bottom pane back into Chips | Log with a
splitter (one commit to revert).

**Still to exercise:**
- Spectrum and Apple IIe presets in both modes (ROMs needed)
- Drag-and-drop of a `.d64` from Finder onto the window
- Full quit and relaunch: splits, tabs, monitor scale, mode restored
- Parts tab forms (moved, not rewritten): add a ROM file, Banked RAM,
  Switchable Region, Bank Controller
- Breaks tab: add a breakpoint by address, hit it, click it to navigate
- Save Machine Config, then load it from the Recent row

**When testing is done:** merge `feature/ui-redesign` into `dev`
(fast-forward is fine), leave the CHANGELOG under `[Unreleased]`, and
decide the version at release time per the shipping rules in CLAUDE.md.
