#include "Application.h"
#include "gui/ui/Theme.h"
#include "gui/ui/Widgets.h"

#include <algorithm>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Command Center — builder and debugger in one fixed grid. Nothing floats:
//
//   ┌────────────┬──────────────┬─────────┐
//   │ Screen     │ Disassembly  │ Machine │
//   │            │ Memory Breaks│  map /  │
//   ├─────┬──────┴──────┬───────┤ parts / │
//   │ CPU │ Chips       │ Log   │ inspect │
//   └─────┴─────────────┴───────┴─────────┘
//
// Two splitters (left|Machine, top|bottom) are draggable and persisted.
// ---------------------------------------------------------------------------

namespace {

constexpr float kGap      = 8.0f;
constexpr float kPaneHdrH = 30.0f;
constexpr float kSplitW   = 6.0f;
constexpr float kCpuStripH = 58.0f;

// A pane: rounded panel with a header strip. Returns true when the body is
// visible; call endPane() regardless.
bool beginPane(const char* id, const ImVec2& size, ImGuiWindowFlags bodyFlags = 0) {
    const ui::Palette& t = ui::theme();
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, t.panel);
    ImGui::PushStyleColor(ImGuiCol_Border, t.border);
    const bool open = ImGui::BeginChild(id, size, ImGuiChildFlags_Borders,
                                        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | bodyFlags);
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);
    return open;
}

void endPane() { ImGui::EndChild(); }

// Header strip: muted uppercase label; leaves the cursor at the start of the
// body with normal padding restored.
void paneHeader(const char* label) {
    const ui::Palette& t = ui::theme();
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const float  w  = ImGui::GetContentRegionAvail().x;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddLine({ p0.x, p0.y + kPaneHdrH }, { p0.x + w, p0.y + kPaneHdrH }, ui::u32(t.border));
    ImGui::SetCursorScreenPos({ p0.x + 12.0f, p0.y + (kPaneHdrH - ImGui::GetTextLineHeight()) * 0.5f });
    ImGui::TextColored(t.textMuted, "%s", label);
    ImGui::SetCursorScreenPos({ p0.x, p0.y + kPaneHdrH });
}

// Body region with padding and its own scrolling.
bool beginBody(const char* id, bool scroll = true) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 8.0f));
    const bool open = ImGui::BeginChild(id, { 0.0f, 0.0f }, ImGuiChildFlags_AlwaysUseWindowPadding,
                                        scroll ? 0 : (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse));
    ImGui::PopStyleVar();
    return open;
}
void endBody() { ImGui::EndChild(); }

// Tab strip inside a pane header. Tabs that do not fit collapse into a
// "More" menu; the selected tab is always shown. tips (optional) are
// full names shown on hover.
void headerTabs(const char* const* labels, int n, int& sel, const char* const* tips = nullptr) {
    const ui::Palette& t = ui::theme();
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const float  w  = ImGui::GetContentRegionAvail().x;
    ImGui::GetWindowDrawList()->AddLine({ p0.x, p0.y + kPaneHdrH }, { p0.x + w, p0.y + kPaneHdrH }, ui::u32(t.border));
    ImGui::SetCursorScreenPos({ p0.x + 6.0f, p0.y + 4.0f });
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 4.0f));

    // Measure: how many tabs fit, leaving room for a More button if needed.
    const float padX  = 20.0f + 2.0f;
    const float moreW = ImGui::CalcTextSize("More " "\xe2\x96\xbc").x + padX;
    float total = 0.0f;
    std::vector<float> tw(n);
    for (int i = 0; i < n; ++i) { tw[i] = ImGui::CalcTextSize(labels[i]).x + padX; total += tw[i]; }
    const float avail = w - 12.0f;
    int fit = n;
    if (total > avail) {
        float used = moreW;
        fit = 0;
        for (int i = 0; i < n; ++i) { if (used + tw[i] > avail) break; used += tw[i]; ++fit; }
        if (fit < 1) fit = 1;
    }

    // Draw the visible set: the first `fit` tabs, with the selected tab
    // swapped in for the last slot if it would otherwise be hidden.
    std::vector<int> shown;
    for (int i = 0; i < fit; ++i) shown.push_back(i);
    if (sel >= fit && fit > 0) shown[fit - 1] = sel;

    for (size_t k = 0; k < shown.size(); ++k) {
        const int i  = shown[k];
        const bool on = (sel == i);
        ImGui::PushStyleColor(ImGuiCol_Button,        on ? t.controlHover : ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, t.controlHover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  t.controlActive);
        ImGui::PushStyleColor(ImGuiCol_Text,          on ? t.text : t.textMuted);
        ImGui::PushID(i);
        if (ImGui::Button(labels[i])) sel = i;
        ImGui::PopID();
        ImGui::PopStyleColor(4);
        if (tips && tips[i] && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tips[i]);
        ImGui::SameLine();
    }
    if (fit < n) {
        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, t.controlHover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  t.controlActive);
        ImGui::PushStyleColor(ImGuiCol_Text,          t.textMuted);
        if (ImGui::Button("More \xe2\x96\xbc")) ImGui::OpenPopup("##moretabs");
        ImGui::PopStyleColor(4);
        if (ImGui::BeginPopup("##moretabs")) {
            for (int i = 0; i < n; ++i) {
                if (ImGui::MenuItem(tips && tips[i] ? tips[i] : labels[i], nullptr, sel == i)) sel = i;
            }
            ImGui::EndPopup();
        }
    }
    ImGui::NewLine();
    ImGui::PopStyleVar(2);
    ImGui::SetCursorScreenPos({ p0.x, p0.y + kPaneHdrH });
}

// Short tab name for a chip: the part before " (" and without a leading
// "MOS ", so "VIC-IIe (MOS 6566)" becomes "VIC-IIe" and "Drive 8 (1541)"
// becomes "Drive 8". An address range (" $D000-$D3FF") goes too.
std::string shortTab(const std::string& full) {
    std::string s = full;
    const size_t paren = s.find(" (");
    if (paren != std::string::npos) s.erase(paren);
    const size_t range = s.find(" $");
    if (range != std::string::npos) s.erase(range);
    if (s.rfind("MOS ", 0) == 0) s.erase(0, 4);
    if (s == "Epyx FastLoad Cart") s = "Epyx";
    return s;
}

// Invisible drag handle. Adjusts *ratio within [minR, maxR] by delta / span.
void splitter(const char* id, bool vertical, const ImVec2& pos, float length,
              float& ratio, float span, float minR, float maxR) {
    ImGui::SetCursorScreenPos(vertical ? ImVec2(pos.x - kSplitW * 0.5f, pos.y)
                                       : ImVec2(pos.x, pos.y - kSplitW * 0.5f));
    ImGui::InvisibleButton(id, vertical ? ImVec2(kSplitW, length) : ImVec2(length, kSplitW));
    if (ImGui::IsItemHovered() || ImGui::IsItemActive())
        ImGui::SetMouseCursor(vertical ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
    if (ImGui::IsItemActive()) {
        const float d = vertical ? ImGui::GetIO().MouseDelta.x : ImGui::GetIO().MouseDelta.y;
        ratio = std::clamp(ratio + d / span, minR, maxR);
    }
}

} // namespace

// ---------------------------------------------------------------------------

void Application::drawCCDebugPane() {
    static const char* tabs[] = { "Disassembly", "Memory", "Breaks" };
    headerTabs(tabs, 3, ccDebugTab_);
    if (beginBody("body", ccDebugTab_ != 0)) {
        switch (ccDebugTab_) {
            case 0: drawDisasmContent(); break;
            case 1: drawMemoryContent(); break;
            default:
                ui::SectionHeader("Breakpoints");
                drawBreakpointsContent();
                ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
                ui::SectionHeader("Watchpoints");
                drawWatchpointsContent();
                break;
        }
    }
    endBody();
}

void Application::drawCCBottomPane() {
    // One tabbed pane: Log first, then every chip / peripheral panel and
    // the keyboard matrix for the chip that owns it.
    struct Tab { std::string label; std::function<void()> draw; bool scroll; };
    std::vector<Tab> tabs;
    tabs.push_back({ "Log", [this] { drawLogContent(); }, false });

    for (const auto& entry : machine_.panelDevices()) {
        IHasPanel* panel = entry.panel;
        tabs.push_back({ entry.label, [panel] { panel->drawPanelContent(); }, true });
        if (entry.device == &machine_.cia1())
            tabs.push_back({ "Keyboard", [this] { drawC64KeyMatrixContent(); }, true });
        else if (entry.device == &machine_.ula())
            tabs.push_back({ "Keyboard", [this] { drawSpectrumKeyMatrixContent(); }, true });
    }
    for (IPeripheral* p : peripherals_) {
        if (auto* hp = dynamic_cast<IHasPanel*>(p))
            tabs.push_back({ p->peripheralName(), [hp] { hp->drawPanelContent(); }, true });
    }

    std::vector<std::string> shortNames;
    for (const auto& t : tabs) shortNames.push_back(shortTab(t.label));
    // Two of the same chip: CIA 1 and CIA 2.
    const std::vector<std::string> plain = shortNames;
    for (size_t i = 0; i < plain.size(); ++i) {
        if (std::count(plain.begin(), plain.end(), plain[i]) < 2) continue;
        shortNames[i] += " " + std::to_string(std::count(plain.begin(), plain.begin() + long(i), plain[i]) + 1);
    }
    std::vector<const char*> labels, tips;
    for (size_t i = 0; i < tabs.size(); ++i) {
        labels.push_back(shortNames[i].c_str());
        tips.push_back(tabs[i].label.c_str());
    }
    if (ccChipTab_ >= (int)tabs.size()) ccChipTab_ = 0;
    headerTabs(labels.data(), (int)labels.size(), ccChipTab_, tips.data());
    if (beginBody("body", tabs[ccChipTab_].scroll)) tabs[ccChipTab_].draw();
    endBody();
}

// Always-visible register strip: one line of registers, one of flags.
void Application::drawCCCpuStrip() {
    const ui::Palette& t = ui::theme();
    ICPU& cpu = machine_.cpu();
    const uint8_t p = cpu.regP();

    ImGui::SetCursorPos({ 12.0f, 7.0f });
    ImGui::PushFont(ui::fontUIBold());
    ImGui::TextUnformatted(cpu.cpuName());
    ImGui::PopFont();

    ui::PushMono();
    ImGui::SameLine(0.0f, 18.0f);
    auto reg = [&](const char* name, unsigned v, int digits) {
        ImGui::TextDisabled("%s", name);
        ImGui::SameLine(0.0f, 4.0f);
        if (digits == 4) ImGui::Text("%04X", v); else ImGui::Text("%02X", v);
        ImGui::SameLine(0.0f, 14.0f);
    };
    const bool z80 = std::string(cpu.cpuName()).find("Z80") != std::string::npos;
    reg("PC", cpu.getPC(), 4);
    if (!z80) {
    reg("A",  cpu.regA(),  2);
    reg("X",  cpu.regX(),  2);
    reg("Y",  cpu.regY(),  2);
    reg("SP", cpu.regSP(), 2);
    reg("P",  p,           2);
    }
    ImGui::TextDisabled("cycles");
    ImGui::SameLine(0.0f, 4.0f);
    ImGui::Text("%llu", (unsigned long long)cycleCount_);
    ImGui::SameLine(0.0f, 14.0f);
    if (emulatorRunning_) ImGui::TextColored(t.ok, "running");
    else                  ImGui::TextColored(t.warn, "paused");

    ImGui::SetCursorPos({ 12.0f, 7.0f + ImGui::GetTextLineHeightWithSpacing() });
    if (z80) {
        ImGui::TextUnformatted(cpu.stateString().c_str());
        ImGui::PopFont();
        return;
    }
    ImGui::TextDisabled("flags");
    ImGui::SameLine(0.0f, 8.0f);
    ui::FlagBit("N", p & 0x80); ui::FlagBit("V", p & 0x40); ui::FlagBit("-", p & 0x20);
    ui::FlagBit("B", p & 0x10); ui::FlagBit("D", p & 0x08); ui::FlagBit("I", p & 0x04);
    ui::FlagBit("Z", p & 0x02); ui::FlagBit("C", p & 0x01);
    ImGui::NewLine();
    ImGui::PopFont();
}

void Application::drawCCMachinePane() {
    static const char* tabs[] = { "Map", "Parts" };
    headerTabs(tabs, 2, ccMachineTab_);
    if (beginBody("body")) {
        if (ccMachineTab_ == 0) drawDesignerMapTab();
        else                    drawDesignerPartsTab();
    }
    endBody();
}

// ---------------------------------------------------------------------------

void Application::drawCommandCenter() {
    const ui::Palette& t = ui::theme();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 pos  { vp->WorkPos.x, vp->WorkPos.y + kToolbarH };
    const ImVec2 size { vp->WorkSize.x, vp->WorkSize.y - kToolbarH - kStatusH };

    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    ImGui::SetNextWindowViewport(vp->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(kGap, kGap));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, t.bg);
    ImGui::Begin("##commandcenter", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking |
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar |
                 ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);

    // Geometry ---------------------------------------------------------------
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float  W = size.x - kGap * 2.0f;
    const float  H = size.y - kGap * 2.0f;

    const float leftW   = std::floor(W * ccSplitX_) - kGap * 0.5f;
    const float rightW  = W - leftW - kGap;
    const float topH    = std::floor(H * ccSplitY_) - kGap * 0.5f;
    const float botH    = H - topH - kGap;

    // Top row: Screen | Debug (55 / 45 of the left area)
    const float screenW = std::floor(leftW * 0.55f) - kGap * 0.5f;
    const float debugW  = leftW - screenW - kGap;
    // CPU strip between the rows, then one tabbed bottom pane.
    const float cpuH    = kCpuStripH;
    const float bottomH = botH - cpuH - kGap;

    // Screen -------------------------------------------------------------------
    ImGui::SetCursorScreenPos(origin);
    if (beginPane("screen", { screenW, topH })) {
        paneHeader("SCREEN");
        if (beginBody("body", false)) drawScreenContent();
        endBody();
    }
    endPane();

    // Debug --------------------------------------------------------------------
    ImGui::SetCursorScreenPos({ origin.x + screenW + kGap, origin.y });
    if (beginPane("debug", { debugW, topH })) drawCCDebugPane();
    endPane();

    // Machine (full height) ----------------------------------------------------
    ImGui::SetCursorScreenPos({ origin.x + leftW + kGap, origin.y });
    if (beginPane("machine", { rightW, H })) drawCCMachinePane();
    endPane();

    // CPU strip ----------------------------------------------------------------
    const float cpuY = origin.y + topH + kGap;
    ImGui::SetCursorScreenPos({ origin.x, cpuY });
    if (beginPane("cpu", { leftW, cpuH })) drawCCCpuStrip();
    endPane();

    // Bottom pane: Log + chips ---------------------------------------------------
    const float botY = cpuY + cpuH + kGap;
    ImGui::SetCursorScreenPos({ origin.x, botY });
    if (beginPane("bottom", { leftW, bottomH })) drawCCBottomPane();
    endPane();

    // Splitters ----------------------------------------------------------------
    splitter("##splitx", true,  { origin.x + leftW + kGap * 0.5f, origin.y }, H, ccSplitX_, W, 0.55f, 0.85f);
    splitter("##splity", false, { origin.x, origin.y + topH + kGap * 0.5f }, leftW, ccSplitY_, H, 0.40f, 0.80f);

    ImGui::End();
}
