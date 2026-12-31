#pragma once

#include <cstdint>
#include <cfloat>
#include <cstdio>
#include <cstring>
#include <imgui.h>
#include <string>

#include "gui/ui/Theme.h"

// ---------------------------------------------------------------------------
// ui::Widgets — small shared drawing helpers so every panel formats hex the
// same way and uses the same semantic colours.
// ---------------------------------------------------------------------------
namespace ui {

// --- Hex formatting --------------------------------------------------------
// One formatter for the whole app: uppercase, zero-padded, '$' prefix.

inline std::string hex8(uint8_t v)   { char b[8];  std::snprintf(b, sizeof b, "$%02X", v); return b; }
inline std::string hex16(uint16_t v) { char b[8];  std::snprintf(b, sizeof b, "$%04X", v); return b; }

// Bare (no '$') variants for table cells and input defaults.
inline std::string hex8bare(uint8_t v)   { char b[8]; std::snprintf(b, sizeof b, "%02X", v); return b; }
inline std::string hex16bare(uint16_t v) { char b[8]; std::snprintf(b, sizeof b, "%04X", v); return b; }

// --- Semantic text ---------------------------------------------------------

inline void TextMuted(const char* s)   { ImGui::TextColored(theme().textMuted, "%s", s); }
inline void TextOk(const char* s)      { ImGui::TextColored(theme().ok,   "%s", s); }
inline void TextWarn(const char* s)    { ImGui::TextColored(theme().warn, "%s", s); }
inline void TextErr(const char* s)     { ImGui::TextColored(theme().err,  "%s", s); }
inline void TextAccent(const char* s)  { ImGui::TextColored(theme().accent, "%s", s); }

// Status message: red when isErr, green otherwise. Skips empty strings.
inline void StatusText(const std::string& msg, bool isErr) {
    if (msg.empty()) return;
    if (isErr) TextErr(msg.c_str()); else TextOk(msg.c_str());
}

// Section heading inside a panel: bold face in the accent colour. Does not
// break the line, so callers may place controls beside it with SameLine().
inline void SectionHeader(const char* label) {
    ImGui::PushFont(fontUIBold());
    ImGui::TextColored(theme().accent, "%s", label);
    ImGui::PopFont();
}

// Bit / flag indicator: bright when set, muted when clear. Leaves the
// cursor on the same line so callers can chain several.
inline void FlagBit(const char* name, bool set, float spacing = 4.0f) {
    if (set) ImGui::TextColored(theme().ok, "%s", name);
    else     ImGui::TextDisabled("%s", name);
    ImGui::SameLine(0.0f, spacing);
}

// Mode indicator (VIC BM/ECM/MCM, SID SYNC/RING …): warn colour when set.
inline void ModeBit(const char* name, bool set, float spacing = 4.0f) {
    if (set) ImGui::TextColored(theme().warn, "%s", name);
    else     ImGui::TextDisabled("%s", name);
    ImGui::SameLine(0.0f, spacing);
}

// Small filled circle used as an activity / status light.
inline void StatusDot(const ImVec4& color, float radius = 4.0f) {
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float  h = ImGui::GetTextLineHeight();
    ImGui::GetWindowDrawList()->AddCircleFilled(
        { p.x + radius, p.y + h * 0.5f }, radius, u32(color));
    ImGui::Dummy({ radius * 2.0f, h });
}

// Wrapped text limited to maxLines. If the text needs more, the last shown
// line is cut and ends with an ellipsis. Returns true when truncated so the
// caller can offer the full text as a tooltip.
inline bool TextWrappedClamped(const char* text, int maxLines, const ImVec4& color) {
    ImFont* font  = ImGui::GetFont();
    const float size  = ImGui::GetFontSize();
    const float wrapW = ImGui::GetContentRegionAvail().x;
    const char* end   = text + std::strlen(text);
    const char* p     = text;
    bool truncated = false;
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    for (int line = 0; line < maxLines && p < end; ++line) {
        // Explicit newlines break lines too.
        const char* nl = (const char*)std::memchr(p, '\n', size_t(end - p));
        const char* segEnd = nl ? nl : end;
        const char* cut = font->CalcWordWrapPositionA(1.0f, p, segEnd, wrapW);
        if (cut == p) cut = segEnd;                     // one very long word
        const bool lastLine = (line == maxLines - 1);
        const bool more     = (cut < end);
        if (lastLine && more) {
            // Shrink until "text…" fits.
            const float ellW = font->CalcTextSizeA(size, FLT_MAX, 0.0f, "...").x;
            const char* e = cut;
            while (e > p && font->CalcTextSizeA(size, FLT_MAX, 0.0f, p, e).x + ellW > wrapW) --e;
            while (e > p && e[-1] == ' ') --e;
            std::string out(p, e); out += "...";
            ImGui::TextUnformatted(out.c_str());
            truncated = true;
            break;
        }
        ImGui::TextUnformatted(p, cut);
        p = cut;
        if (p < end && (*p == ' ' || *p == '\n')) ++p;
    }
    ImGui::PopStyleColor();
    return truncated;
}

// Push the monospace font for a scope; pairs with ImGui::PopFont().
inline void PushMono() { ImGui::PushFont(fontMono()); }

} // namespace ui
