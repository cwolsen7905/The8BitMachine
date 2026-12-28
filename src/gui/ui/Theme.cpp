#include "gui/ui/Theme.h"

#include <filesystem>
#include <string>

namespace ui {
namespace {

constexpr ImVec4 rgb(int r, int g, int b, float a = 1.0f) {
    return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a);
}

Palette g_palette;
Accent  g_accent = Accent::Custom;
ImFont* g_fontUI     = nullptr;
ImFont* g_fontUIBold = nullptr;
ImFont* g_fontMono   = nullptr;

ImVec4 accentColor(Accent a) {
    switch (a) {
        case Accent::C64:      return rgb(0x4d, 0x9f, 0xff);
        case Accent::Vic20:    return rgb(0x4f, 0xd0, 0xe0);
        case Accent::Pet:      return rgb(0x7d, 0xe0, 0x9a);
        case Accent::Spectrum: return rgb(0xe0, 0xb3, 0x4a);
        case Accent::AppleII:  return rgb(0x6f, 0xd3, 0x8a);
        case Accent::AppleIIPlus: return rgb(0xe0, 0x7a, 0x9a);
        case Accent::Custom:   return rgb(0xe0, 0x9a, 0x3a);
    }
    return rgb(0x4d, 0x9f, 0xff);
}

void buildPalette() {
    Palette& p = g_palette;
    p.bg            = rgb(0x17, 0x16, 0x1b);
    p.panel         = rgb(0x1d, 0x1c, 0x22);
    p.panelAlt      = rgb(0x23, 0x21, 0x28);
    p.control       = rgb(0x21, 0x1f, 0x26);
    p.controlHover  = rgb(0x2a, 0x28, 0x31);
    p.controlActive = rgb(0x34, 0x32, 0x3b);
    p.border        = rgb(0x2b, 0x2a, 0x32);
    p.borderStrong  = rgb(0x34, 0x32, 0x3b);

    p.text        = rgb(0xe9, 0xe6, 0xe0);
    p.textMuted   = rgb(0x8d, 0x8a, 0x94);
    p.textHeading = rgb(0x8d, 0x8a, 0x94);

    p.accent = accentColor(g_accent);
    p.ok     = rgb(0x6f, 0xd3, 0x8a);
    p.warn   = rgb(0xe0, 0xb3, 0x4a);
    p.err    = rgb(0xe0, 0x5a, 0x4a);
    p.label  = rgb(0x6f, 0xa4, 0xd8);

    p.tintRom    = rgb(0x5c, 0x4a, 0x1e, 0.55f);
    p.tintIo     = rgb(0x1f, 0x3a, 0x5c, 0.55f);
    p.tintPc     = ImVec4(p.accent.x, p.accent.y, p.accent.z, 0.35f);
    p.tintWarn   = ImVec4(p.warn.x, p.warn.y, p.warn.z, 0.30f);
    p.tintErr    = ImVec4(p.err.x, p.err.y, p.err.z, 0.30f);
    p.tintSelect = ImVec4(p.accent.x, p.accent.y, p.accent.z, 0.22f);
}

void pushStyleColors() {
    const Palette& p = g_palette;
    ImVec4* c = ImGui::GetStyle().Colors;

    c[ImGuiCol_Text]                  = p.text;
    c[ImGuiCol_TextDisabled]          = p.textMuted;
    c[ImGuiCol_WindowBg]              = p.panel;
    c[ImGuiCol_ChildBg]               = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_PopupBg]               = p.panelAlt;
    c[ImGuiCol_Border]                = p.border;
    c[ImGuiCol_BorderShadow]          = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg]               = p.control;
    c[ImGuiCol_FrameBgHovered]        = p.controlHover;
    c[ImGuiCol_FrameBgActive]         = p.controlActive;
    c[ImGuiCol_TitleBg]               = p.bg;
    c[ImGuiCol_TitleBgActive]         = p.panelAlt;
    c[ImGuiCol_TitleBgCollapsed]      = p.bg;
    c[ImGuiCol_MenuBarBg]             = p.panel;
    c[ImGuiCol_ScrollbarBg]           = p.bg;
    c[ImGuiCol_ScrollbarGrab]         = p.controlActive;
    c[ImGuiCol_ScrollbarGrabHovered]  = p.textMuted;
    c[ImGuiCol_ScrollbarGrabActive]   = p.textMuted;
    c[ImGuiCol_CheckMark]             = p.accent;
    c[ImGuiCol_SliderGrab]            = p.accent;
    c[ImGuiCol_SliderGrabActive]      = p.accent;
    c[ImGuiCol_Button]                = p.control;
    c[ImGuiCol_ButtonHovered]         = p.controlHover;
    c[ImGuiCol_ButtonActive]          = p.controlActive;
    c[ImGuiCol_Header]                = p.controlHover;
    c[ImGuiCol_HeaderHovered]         = p.controlActive;
    c[ImGuiCol_HeaderActive]          = p.controlActive;
    c[ImGuiCol_Separator]             = p.border;
    c[ImGuiCol_SeparatorHovered]      = p.accent;
    c[ImGuiCol_SeparatorActive]       = p.accent;
    c[ImGuiCol_ResizeGrip]            = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ResizeGripHovered]     = p.accent;
    c[ImGuiCol_ResizeGripActive]      = p.accent;
    c[ImGuiCol_Tab]                   = p.bg;
    c[ImGuiCol_TabHovered]            = p.controlHover;
    c[ImGuiCol_TabSelected]           = p.panel;
    c[ImGuiCol_TabSelectedOverline]   = p.accent;
    c[ImGuiCol_TabDimmed]             = p.bg;
    c[ImGuiCol_TabDimmedSelected]     = p.panel;
    c[ImGuiCol_TabDimmedSelectedOverline] = p.border;
    c[ImGuiCol_DockingPreview]        = p.tintSelect;
    c[ImGuiCol_DockingEmptyBg]        = p.bg;
    c[ImGuiCol_PlotLines]             = p.accent;
    c[ImGuiCol_PlotLinesHovered]      = p.ok;
    c[ImGuiCol_PlotHistogram]         = p.accent;
    c[ImGuiCol_PlotHistogramHovered]  = p.ok;
    c[ImGuiCol_TableHeaderBg]         = p.panelAlt;
    c[ImGuiCol_TableBorderStrong]     = p.borderStrong;
    c[ImGuiCol_TableBorderLight]      = p.border;
    c[ImGuiCol_TableRowBg]            = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TableRowBgAlt]         = ImVec4(1, 1, 1, 0.025f);
    c[ImGuiCol_TextSelectedBg]        = p.tintSelect;
    c[ImGuiCol_DragDropTarget]        = p.accent;
    c[ImGuiCol_NavHighlight]          = p.accent;
    c[ImGuiCol_NavWindowingHighlight] = p.accent;
    c[ImGuiCol_NavWindowingDimBg]     = ImVec4(0, 0, 0, 0.5f);
    c[ImGuiCol_ModalWindowDimBg]      = ImVec4(0, 0, 0, 0.6f);
}

} // namespace

const Palette& theme() { return g_palette; }

void applyTheme() {
    buildPalette();
    pushStyleColors();

    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowPadding     = { 12.0f, 10.0f };
    s.FramePadding      = { 8.0f, 5.0f };
    s.CellPadding       = { 6.0f, 3.0f };
    s.ItemSpacing       = { 8.0f, 6.0f };
    s.ItemInnerSpacing  = { 6.0f, 4.0f };
    s.IndentSpacing     = 18.0f;
    s.ScrollbarSize     = 12.0f;
    s.GrabMinSize       = 10.0f;

    s.WindowBorderSize  = 1.0f;
    s.ChildBorderSize   = 1.0f;
    s.PopupBorderSize   = 1.0f;
    s.FrameBorderSize   = 1.0f;
    s.TabBorderSize     = 0.0f;
    s.TabBarBorderSize  = 1.0f;

    s.WindowRounding    = 8.0f;
    s.ChildRounding     = 6.0f;
    s.FrameRounding     = 6.0f;
    s.PopupRounding     = 6.0f;
    s.ScrollbarRounding = 6.0f;
    s.GrabRounding      = 6.0f;
    s.TabRounding       = 6.0f;

    s.WindowTitleAlign  = { 0.0f, 0.5f };
    s.SeparatorTextBorderSize = 1.0f;
    s.SeparatorTextAlign      = { 0.0f, 0.5f };
    s.SeparatorTextPadding    = { 0.0f, 4.0f };
}

void setAccent(Accent a) {
    g_accent = a;
    buildPalette();
    pushStyleColors();
}

Accent accent() { return g_accent; }

void loadFonts(const char* basePath, float dpiScale) {
    namespace fs = std::filesystem;
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();

    const fs::path dir = fs::path(basePath ? basePath : "") / "assets" / "fonts";
    const float uiPx   = 15.0f * dpiScale;
    const float monoPx = 14.0f * dpiScale;

    // Beyond Latin-1: dashes, quotes and ellipsis, arrows, and the two
    // triangles used as markers. Anything else is drawn as "?".
    static const ImWchar kRanges[]   = { 0x0020, 0x00FF, 0x2010, 0x2027, 0x2190, 0x2193,
                                         0x25B6, 0x25B6, 0x25BC, 0x25BC, 0 };
    static const ImWchar kTriangles[] = { 0x25B6, 0x25B6, 0x25BC, 0x25BC, 0 };

    auto load = [&](const char* file, float px, const ImWchar* ranges = nullptr, bool merge = false) -> ImFont* {
        const fs::path p = dir / file;
        std::error_code ec;
        if (!fs::exists(p, ec)) return nullptr;
        ImFontConfig cfg;
        cfg.MergeMode = merge;
        return io.Fonts->AddFontFromFileTTF(p.string().c_str(), px, &cfg, ranges ? ranges : kRanges);
    };

    g_fontUI     = load("ChakraPetch-Regular.ttf",  uiPx);
    g_fontUIBold = load("ChakraPetch-SemiBold.ttf", uiPx);
    g_fontMono   = load("IBMPlexMono-Regular.ttf",  monoPx);
    if (g_fontMono) load("ChakraPetch-Regular.ttf", monoPx, kTriangles, true);   // Plex Mono has none

    if (!g_fontUI) {
        // Bundled fonts missing — fall back to the built-in bitmap font so
        // the app still runs from a bare build directory.
        ImFontConfig cfg;
        cfg.SizePixels = 13.0f * dpiScale;
        g_fontUI = io.Fonts->AddFontDefault(&cfg);
    }
    if (!g_fontUIBold) g_fontUIBold = g_fontUI;
    if (!g_fontMono)   g_fontMono   = g_fontUI;

    io.FontDefault     = g_fontUI;
    io.FontGlobalScale = 1.0f / dpiScale;
}

ImFont* fontUI()     { return g_fontUI; }
ImFont* fontUIBold() { return g_fontUIBold; }
ImFont* fontMono()   { return g_fontMono; }

} // namespace ui
