#include "Application.h"
#include "gui/ui/Theme.h"
#include "gui/ui/Widgets.h"

#include <algorithm>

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
    const bool open = ImGui::BeginChild(id, { 0.0f, 0.0f }, ImGuiChildFlags_None,
                                        scroll ? 0 : (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse));
    ImGui::PopStyleVar();
    return open;
}
void endBody() { ImGui::EndChild(); }

// Tab strip inside a pane header. Returns the selected index (updates sel).
void headerTabs(const char* const* labels, int n, int& sel) {
    const ui::Palette& t = ui::theme();
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const float  w  = ImGui::GetContentRegionAvail().x;
    ImGui::GetWindowDrawList()->AddLine({ p0.x, p0.y + kPaneHdrH }, { p0.x + w, p0.y + kPaneHdrH }, ui::u32(t.border));
    ImGui::SetCursorScreenPos({ p0.x + 6.0f, p0.y + 4.0f });
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 4.0f));
    for (int i = 0; i < n; ++i) {
        const bool on = (sel == i);
        ImGui::PushStyleColor(ImGuiCol_Button,        on ? t.controlHover : ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, t.controlHover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  t.controlActive);
        ImGui::PushStyleColor(ImGuiCol_Text,          on ? t.text : t.textMuted);
        if (ImGui::Button(labels[i])) sel = i;
        ImGui::PopStyleColor(4);
        if (i + 1 < n) ImGui::SameLine();
    }
    ImGui::PopStyleVar(2);
    ImGui::SetCursorScreenPos({ p0.x, p0.y + kPaneHdrH });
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

void Application::drawCCChipsPane() {
    // Collect tabs: bus/contained devices with panels, peripherals with
    // panels, and the keyboard matrix for the chip that owns it.
    struct Tab { std::string label; std::function<void()> draw; };
    std::vector<Tab> tabs;

    for (const auto& entry : machine_.panelDevices()) {
        IHasPanel* panel = entry.panel;
        tabs.push_back({ entry.label, [panel] { panel->drawPanelContent(); } });
        if (entry.device == &machine_.cia1())
            tabs.push_back({ "Keyboard", [this] { drawC64KeyMatrixContent(); } });
        else if (entry.device == &machine_.ula())
            tabs.push_back({ "Keyboard", [this] { drawSpectrumKeyMatrixContent(); } });
    }
    for (IPeripheral* p : peripherals_) {
        if (auto* hp = dynamic_cast<IHasPanel*>(p))
            tabs.push_back({ p->peripheralName(), [hp] { hp->drawPanelContent(); } });
    }

    if (tabs.empty()) {
        paneHeader("CHIPS");
        if (beginBody("body")) ui::TextMuted("No chips with a panel on this machine.");
        endBody();
        return;
    }

    std::vector<const char*> labels;
    for (const auto& t : tabs) labels.push_back(t.label.c_str());
    if (ccChipTab_ >= (int)tabs.size()) ccChipTab_ = 0;
    headerTabs(labels.data(), (int)labels.size(), ccChipTab_);
    if (beginBody("body")) tabs[ccChipTab_].draw();
    endBody();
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
    // Bottom row: CPU | Chips | Log (30 / 40 / 30)
    const float cpuW    = std::floor(leftW * 0.30f) - kGap * 0.5f;
    const float logW    = std::floor(leftW * 0.30f) - kGap * 0.5f;
    const float chipsW  = leftW - cpuW - logW - kGap * 2.0f;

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

    // CPU ----------------------------------------------------------------------
    const float botY = origin.y + topH + kGap;
    ImGui::SetCursorScreenPos({ origin.x, botY });
    if (beginPane("cpu", { cpuW, botH })) {
        paneHeader("CPU");
        if (beginBody("body")) drawCpuContent();
        endBody();
    }
    endPane();

    // Chips --------------------------------------------------------------------
    ImGui::SetCursorScreenPos({ origin.x + cpuW + kGap, botY });
    if (beginPane("chips", { chipsW, botH })) drawCCChipsPane();
    endPane();

    // Log ----------------------------------------------------------------------
    ImGui::SetCursorScreenPos({ origin.x + cpuW + chipsW + kGap * 2.0f, botY });
    if (beginPane("log", { logW, botH })) {
        paneHeader("LOG");
        if (beginBody("body", false)) drawLogContent();
        endBody();
    }
    endPane();

    // Splitters ----------------------------------------------------------------
    splitter("##splitx", true,  { origin.x + leftW + kGap * 0.5f, origin.y }, H, ccSplitX_, W, 0.55f, 0.85f);
    splitter("##splity", false, { origin.x, origin.y + topH + kGap * 0.5f }, leftW, ccSplitY_, H, 0.40f, 0.80f);

    ImGui::End();
}
