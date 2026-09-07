#include "Application.h"
#include "gui/ui/Theme.h"
#include "gui/ui/Widgets.h"

#include <algorithm>
#include <cmath>

// ---------------------------------------------------------------------------
// Desk — the nostalgia front. A monitor with the live screen, a small row of
// controls under it, and the machine's peripherals drawn as devices beside it
// with activity lights and drop zones. Drawn over the dock area instead of
// the panels while uiMode_ == Desk.
// ---------------------------------------------------------------------------

namespace {

constexpr float kBezel        = 28.0f;   // bezel thickness around the screen
constexpr float kBezelRound   = 18.0f;
constexpr float kControlsH    = 30.0f;   // row under the screen (LED, scale)
constexpr float kSideW        = 300.0f;  // peripheral column
constexpr float kSideGap      = 36.0f;

std::string fileBase(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    return (slash == std::string::npos) ? path : path.substr(slash + 1);
}

} // namespace

// ---------------------------------------------------------------------------

void Application::drawDeskMonitor(float maxW, float maxH) {
    const ui::Palette& t = ui::theme();
    updateScreenTexture();

    const auto info = machine_.screenInfo();
    const float sw = info.width  > 0 ? float(info.width)  : 320.0f;
    const float sh = info.height > 0 ? float(info.height) : 200.0f;

    // Screen size: integer scale, or the largest whole multiple that fits.
    const float availW = maxW - kBezel * 2.0f;
    const float availH = maxH - kBezel * 2.0f - kControlsH - 8.0f;
    float scale = deskScale_ > 0 ? float(deskScale_)
                                 : std::floor(std::min(availW / sw, availH / sh));
    if (scale < 1.0f) scale = std::min(availW / sw, availH / sh);   // tiny window: shrink
    const ImVec2 sz { sw * scale, sh * scale };

    const ImVec2 bezelSz { sz.x + kBezel * 2.0f, sz.y + kBezel * 2.0f + kControlsH + 8.0f };
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1 { p0.x + bezelSz.x, p0.y + bezelSz.y };
    ImDrawList* dl = ImGui::GetWindowDrawList();

    // Bezel with a soft drop shadow.
    dl->AddRectFilled({ p0.x + 6.0f, p0.y + 14.0f }, { p1.x + 6.0f, p1.y + 14.0f },
                      IM_COL32(0, 0, 0, 110), kBezelRound + 4.0f);
    dl->AddRectFilled(p0, p1, ui::u32(t.panelAlt), kBezelRound);
    dl->AddRect(p0, p1, ui::u32(t.borderStrong), kBezelRound);

    // Screen.
    const ImVec2 s0 { p0.x + kBezel, p0.y + kBezel };
    ImGui::SetCursorScreenPos(s0);
    dl->AddRectFilled(s0, { s0.x + sz.x, s0.y + sz.y }, IM_COL32(0, 0, 0, 255), 6.0f);
    if (screenTex_ && info.width > 0)
        ImGui::Image(static_cast<ImTextureID>(screenTex_), sz);
    else
        ImGui::Dummy(sz);

    // Capture: click the glass to type; focus elsewhere or Ctrl+Shift+K releases.
    if (ImGui::IsItemClicked()) keyboardCaptured_ = true;
    if (keyboardCaptured_)
        dl->AddRect({ s0.x - 2.0f, s0.y - 2.0f }, { s0.x + sz.x + 2.0f, s0.y + sz.y + 2.0f },
                    ui::u32(t.accent), 6.0f, 0, 2.0f);

    // Controls row under the glass.
    ImGui::SetCursorScreenPos({ s0.x, s0.y + sz.y + 12.0f });
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 4.0f));
    {
        const ImVec4 led = emulatorRunning_ ? t.ok : t.textMuted;
        ui::StatusDot(led, 4.0f);
        ImGui::SameLine(0.0f, 6.0f);
        ImGui::TextDisabled(emulatorRunning_ ? "POWER" : "STANDBY");

        // Scale selector, right-aligned in the bezel.
        const char* labels[] = { "Fit", "1x", "2x", "3x", "4x" };
        const int   n = int(sizeof(labels) / sizeof(labels[0]));
        float w = 0.0f;
        for (int i = 0; i < n; ++i) w += ImGui::CalcTextSize(labels[i]).x + 16.0f + 4.0f;
        ImGui::SameLine(sz.x - w + 8.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 3.0f));
        for (int i = 0; i < n; ++i) {
            const bool on = (deskScale_ == i);
            if (on) {
                ImGui::PushStyleColor(ImGuiCol_Button, t.tintSelect);
                ImGui::PushStyleColor(ImGuiCol_Text,   t.accent);
            }
            if (ImGui::SmallButton(labels[i])) deskScale_ = i;
            if (on) ImGui::PopStyleColor(2);
            if (i + 1 < n) ImGui::SameLine();
        }
        ImGui::PopStyleVar(2);
    }
    ImGui::PopStyleVar();

    ImGui::SetCursorScreenPos({ p0.x, p1.y });
    ImGui::Dummy({ bezelSz.x, 0.0f });
}

// ---------------------------------------------------------------------------

void Application::drawDeskPeripheral(IPeripheral* p) {
    const ui::Palette& t = ui::theme();
    ImGui::PushID(p);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, t.panelAlt);
    ImGui::PushStyleColor(ImGuiCol_Border,  t.borderStrong);
    ImGui::BeginChild("periph", { kSideW, 0.0f },
                      ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY);
    ImGui::PopStyleColor(2);

    // Title row: name + activity light.
    ImGui::PushFont(ui::fontUIBold());
    ImGui::TextUnformatted(p->peripheralName());
    ImGui::PopFont();
    {
        const bool busy = p->activity();
        const ImVec4 c = busy ? t.err : t.control;
        ImGui::SameLine(ImGui::GetContentRegionAvail().x + ImGui::GetCursorPosX() - 46.0f);
        ui::StatusDot(c, 4.0f);
        ImGui::SameLine(0.0f, 5.0f);
        if (busy) ImGui::TextColored(t.err, "BUSY");
        else      ImGui::TextDisabled("%s", " idle");
    }
    ImGui::TextDisabled("%s", p->mediaKind());

    // Slot: a dark strip suggesting the drive door or cartridge port.
    {
        const ImVec2 a = ImGui::GetCursorScreenPos();
        const float  w = ImGui::GetContentRegionAvail().x;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(a, { a.x + w, a.y + 14.0f }, ui::u32(t.bg), 3.0f);
        dl->AddRectFilled({ a.x + 6.0f, a.y + 6.0f }, { a.x + w - 6.0f, a.y + 8.0f },
                          ui::u32(t.borderStrong));
        ImGui::Dummy({ w, 14.0f });
    }
    ImGui::Spacing();

    const std::string& img = p->mountedImage();
    if (!img.empty()) {
        ui::PushMono();
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(fileBase(img).c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopFont();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", img.c_str());
        ImGui::Spacing();
        if (ImGui::Button("Eject", { 0.0f, 26.0f })) ejectMedia(p);
        ImGui::SameLine();
        if (ImGui::Button("Swap...", { 0.0f, 26.0f })) browseMedia(p);
    } else {
        // Empty slot: a dashed drop target.
        std::string hint = "Drop a";
        for (size_t i = 0; i < p->mediaExtensions().size(); ++i) {
            hint += (i == 0 ? " ." : " or .") + p->mediaExtensions()[i];
        }
        hint += " here, or click";
        const ImVec2 a = ImGui::GetCursorScreenPos();
        const float  w = ImGui::GetContentRegionAvail().x;
        const float  h = 46.0f;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, t.tintSelect);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  t.tintSelect);
        ImGui::PushStyleColor(ImGuiCol_Text,          t.textMuted);
        ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.5f, 0.5f));
        if (ImGui::Button(hint.c_str(), { w, h })) browseMedia(p);
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(4);
        // Dashed border drawn as short segments.
        const ImU32 col = ui::u32(t.borderStrong);
        const float dash = 6.0f, gap = 4.0f;
        for (float x = a.x; x < a.x + w; x += dash + gap) {
            dl->AddLine({ x, a.y },     { std::min(x + dash, a.x + w), a.y },     col);
            dl->AddLine({ x, a.y + h }, { std::min(x + dash, a.x + w), a.y + h }, col);
        }
        for (float y = a.y; y < a.y + h; y += dash + gap) {
            dl->AddLine({ a.x, y },     { a.x, std::min(y + dash, a.y + h) },     col);
            dl->AddLine({ a.x + w, y }, { a.x + w, std::min(y + dash, a.y + h) }, col);
        }
    }

    if (!p->mountError().empty()) {
        ImGui::Spacing();
        ImGui::PushTextWrapPos(0.0f);
        ui::TextErr(p->mountError().c_str());
        ImGui::PopTextWrapPos();
    }

    // 1541 warp toggle lives on the drive itself.
    if (auto* d = dynamic_cast<Drive1541*>(p)) {
        ImGui::Spacing();
        bool warp = d->warpEnabled();
        if (ImGui::Checkbox("Warp load", &warp)) d->setWarpEnabled(warp);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Inject LOADed files straight into RAM, skipping the IEC bus");
    }

    ImGui::EndChild();
    ImGui::PopID();
}

// ---------------------------------------------------------------------------

void Application::drawDesk() {
    const ui::Palette& t = ui::theme();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 pos  { vp->WorkPos.x, vp->WorkPos.y + kToolbarH };
    const ImVec2 size { vp->WorkSize.x, vp->WorkSize.y - kToolbarH - kStatusH };

    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    ImGui::SetNextWindowViewport(vp->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, t.bg);
    ImGui::Begin("##desk", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking |
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollbar |
                 ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);

    // Soft top-to-bottom shade behind the desk.
    ImGui::GetWindowDrawList()->AddRectFilledMultiColor(
        pos, { pos.x + size.x, pos.y + size.y },
        ui::u32(t.panel), ui::u32(t.panel), ui::u32(t.bg), ui::u32(t.bg));

    // Keyboard capture follows this window's focus; release on request.
    if (releaseCaptureRequest_) {
        ImGui::SetWindowFocus(nullptr);
        releaseCaptureRequest_ = false;
        keyboardCaptured_ = false;
    }
    if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && keyboardCaptured_) {
        keyboardCaptured_ = false;
        machine_.clearKeys();
    }

    const bool  hasSide = !peripherals_.empty();
    const float pad     = 32.0f;
    const float sideW   = hasSide ? (kSideW + kSideGap) : 0.0f;
    const float monMaxW = size.x - pad * 2.0f - sideW;
    const float monMaxH = size.y - pad * 2.0f;

    // Compute the monitor's size first so the block can be centred.
    const auto info = machine_.screenInfo();
    const float sw = info.width  > 0 ? float(info.width)  : 320.0f;
    const float sh = info.height > 0 ? float(info.height) : 200.0f;
    float scale = deskScale_ > 0 ? float(deskScale_)
                                 : std::floor(std::min((monMaxW - kBezel * 2.0f) / sw,
                                                       (monMaxH - kBezel * 2.0f - kControlsH - 8.0f) / sh));
    if (scale < 1.0f) scale = std::min((monMaxW - kBezel * 2.0f) / sw,
                                       (monMaxH - kBezel * 2.0f - kControlsH - 8.0f) / sh);
    const float monW = sw * scale + kBezel * 2.0f;
    const float monH = sh * scale + kBezel * 2.0f + kControlsH + 8.0f;

    const float blockW = monW + sideW;
    const float x0 = pos.x + std::max(pad, (size.x - blockW) * 0.5f);
    const float y0 = pos.y + std::max(pad, (size.y - monH) * 0.5f);

    ImGui::SetCursorScreenPos({ x0, y0 });
    drawDeskMonitor(monMaxW, monMaxH);

    if (hasSide) {
        ImGui::SetCursorScreenPos({ x0 + monW + kSideGap, y0 });
        ImGui::BeginGroup();
        ImGui::TextDisabled("PERIPHERALS");
        ImGui::Spacing();
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 12.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 12.0f));
        for (IPeripheral* p : peripherals_) drawDeskPeripheral(p);
        ImGui::PopStyleVar(4);
        ImGui::EndGroup();
    }

    ImGui::End();
}
