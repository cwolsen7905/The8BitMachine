#pragma once

#include <imgui.h>

// ---------------------------------------------------------------------------
// ui::Theme — the single source of truth for colours and fonts.
//
// Every panel (Application_*.cpp and device drawPanel() implementations)
// takes its colours from ui::theme() instead of literal ImVec4 values, so
// the whole app can be re-skinned from one place and the per-machine accent
// colour can change at runtime.
// ---------------------------------------------------------------------------
namespace ui {

struct Palette {
    // Surfaces
    ImVec4 bg;            // window background behind everything
    ImVec4 panel;         // panel / child window background
    ImVec4 panelAlt;      // cards, raised surfaces
    ImVec4 control;       // buttons, inputs, combo boxes
    ImVec4 controlHover;
    ImVec4 controlActive;
    ImVec4 border;        // hairline separators
    ImVec4 borderStrong;  // control outlines

    // Text
    ImVec4 text;
    ImVec4 textMuted;
    ImVec4 textHeading;   // section headings inside panels

    // Semantic
    ImVec4 accent;        // follows the active machine (see setAccent)
    ImVec4 ok;            // active / set / success
    ImVec4 warn;          // caution, non-fatal
    ImVec4 err;           // errors, breakpoints
    ImVec4 label;         // disassembler ; LABEL annotations

    // Translucent tints (memory viewer, table rows, highlights)
    ImVec4 tintRom;
    ImVec4 tintIo;
    ImVec4 tintPc;
    ImVec4 tintWarn;
    ImVec4 tintErr;
    ImVec4 tintSelect;
};

// Per-machine accent presets. Custom machines use Amber.
enum class Accent { C64, Vic20, Pet, Spectrum, AppleII, AppleIIPlus, Custom };

const Palette& theme();

// Install the dark theme into ImGui::GetStyle(). Call once after CreateContext.
void applyTheme();

// Change the accent colour (header dots, active controls, PC highlight).
void setAccent(Accent a);
Accent accent();

// Load bundled fonts from <basePath>/assets/fonts at the given DPI scale.
// Falls back to ImGui's built-in ProggyClean if the files are missing.
// Must be called before the OpenGL backend builds the font atlas.
void loadFonts(const char* basePath, float dpiScale);

ImFont* fontUI();       // Chakra Petch Regular — general UI text
ImFont* fontUIBold();   // Chakra Petch SemiBold — headings
ImFont* fontMono();     // IBM Plex Mono — registers, hex, disassembly

// ImU32 helper for draw-list calls.
inline ImU32 u32(const ImVec4& c) { return ImGui::ColorConvertFloat4ToU32(c); }

} // namespace ui
