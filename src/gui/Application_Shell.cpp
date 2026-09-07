#include "Application.h"
#include "gui/ui/Theme.h"
#include "gui/ui/Widgets.h"

#include <algorithm>
#include <cmath>

// ---------------------------------------------------------------------------
// Shell — the chrome that surrounds every mode: toolbar under the menu bar,
// status bar along the bottom, the dock area between them, and the F11
// fullscreen view that hides all of it.
// ---------------------------------------------------------------------------

namespace {

constexpr ImGuiWindowFlags kBarFlags =
    ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking |
    ImGuiWindowFlags_NoMove       | ImGuiWindowFlags_NoSavedSettings |
    ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus |
    ImGuiWindowFlags_NoScrollbar  | ImGuiWindowFlags_NoScrollWithMouse;

// Fixed-height strip pinned to the top or bottom of the viewport work area.
bool beginBar(const char* name, float height, bool bottom) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImVec2 pos = vp->WorkPos;
    if (bottom) pos.y += vp->WorkSize.y - height;
    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize({ vp->WorkSize.x, height });
    ImGui::SetNextWindowViewport(vp->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::theme().bg);
    const bool open = ImGui::Begin(name, nullptr, kBarFlags);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
    return open;
}

// Toolbar button with an optional shortcut hint drawn muted after the label.
bool toolButton(const char* label, const char* shortcut = nullptr, bool primary = false) {
    const ui::Palette& t = ui::theme();
    if (primary) {
        ImGui::PushStyleColor(ImGuiCol_Button,        t.accent);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, t.accent);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  t.accent);
        ImGui::PushStyleColor(ImGuiCol_Text,          t.bg);
    }
    std::string text = label;
    if (shortcut) { text += "  "; text += shortcut; }
    const bool clicked = ImGui::Button(text.c_str(), { 0.0f, 30.0f });
    if (primary) ImGui::PopStyleColor(4);
    return clicked;
}

void vSeparator() {
    ImGui::SameLine(0.0f, 10.0f);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddLine(
        { p.x, p.y + 6.0f }, { p.x, p.y + 24.0f }, ui::u32(ui::theme().borderStrong));
    ImGui::Dummy({ 1.0f, 30.0f });
    ImGui::SameLine(0.0f, 10.0f);
}

} // namespace

// Shared speed presets — used by the toolbar combo and the Emulator menu.
const Application::SpeedPreset Application::kSpeedPresets[] = {
    { "60 kHz",  1'000  },
    { "500 kHz", 8'333  },
    { "1 MHz",   16'667 },
    { "2 MHz",   33'333 },
};
const int Application::kSpeedPresetCount =
    int(sizeof(Application::kSpeedPresets) / sizeof(Application::kSpeedPresets[0]));

// ---------------------------------------------------------------------------

void Application::emulatorRun() {
    if (emulatorRunning_) return;
    emulatorRunning_ = true;
    termPrint("[Emulator] Running...");
}

void Application::emulatorPause() {
    if (!emulatorRunning_) return;
    emulatorRunning_ = false;
    termPrint("[Emulator] Paused.");
    termPrint(machine_.cpu().stateString());
}

void Application::toggleFullscreen() {
    fullscreen_ = !fullscreen_;
    SDL_SetWindowFullscreen(window_, fullscreen_ ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    if (fullscreen_) fullscreenHintUntil_ = ImGui::GetTime() + 4.0;
    else             machine_.clearKeys();
}

std::string Application::mountedMediaSummary() const {
    std::string out;
    for (const IPeripheral* p : peripherals_) {
        const std::string& img = p->mountedImage();
        if (img.empty()) continue;
        const size_t slash = img.find_last_of("/\\");
        const std::string base = (slash == std::string::npos) ? img : img.substr(slash + 1);
        if (!out.empty()) out += "  ·  ";
        out += base;
        out += " in ";
        out += p->peripheralName();
    }
    return out;
}

// ---------------------------------------------------------------------------
// Toolbar
// ---------------------------------------------------------------------------

void Application::drawToolbar() {
    if (!beginBar("##toolbar", kToolbarH, false)) { ImGui::End(); return; }
    const ui::Palette& t = ui::theme();

    ImGui::SetCursorPosY((kToolbarH - 30.0f) * 0.5f);

    // Machines screen -------------------------------------------------------
    if (showMachines_) {
        ImGui::PushStyleColor(ImGuiCol_Button, t.tintSelect);
        ImGui::PushStyleColor(ImGuiCol_Text,   t.accent);
    }
    if (toolButton("Machines")) showMachines_ = !showMachines_;
    if (showMachines_) ImGui::PopStyleColor(2);
    vSeparator();

    // Machine identity ------------------------------------------------------
    ui::StatusDot(t.accent, 4.0f);
    ImGui::SameLine(0.0f, 6.0f);
    ImGui::PushFont(ui::fontUIBold());
    ImGui::TextUnformatted(activeMachineName_.empty() ? "Custom machine"
                                                      : activeMachineName_.c_str());
    ImGui::PopFont();
    ImGui::SameLine(0.0f, 8.0f);
    ImGui::TextDisabled("%s", machine_.cpu().cpuName());

    vSeparator();

    // Transport -------------------------------------------------------------
    if (toolButton("Power", "F8")) emulatorReset();
    ImGui::SameLine();
    if (emulatorRunning_) {
        if (toolButton("Pause", "F6")) emulatorPause();
    } else {
        if (toolButton("Run", "F5", true)) emulatorRun();
    }
    ImGui::SameLine();
    if (toolButton("Step", "F10")) emulatorStep();

    vSeparator();

    // Speed -----------------------------------------------------------------
    {
        const char* current = "custom";
        for (int i = 0; i < kSpeedPresetCount; ++i)
            if (kSpeedPresets[i].cycles == cyclesPerFrame_) current = kSpeedPresets[i].label;
        ImGui::SetNextItemWidth(96.0f);
        if (ImGui::BeginCombo("##speed", current)) {
            for (int i = 0; i < kSpeedPresetCount; ++i) {
                const bool sel = kSpeedPresets[i].cycles == cyclesPerFrame_;
                if (ImGui::Selectable(kSpeedPresets[i].label, sel))
                    cyclesPerFrame_ = kSpeedPresets[i].cycles;
                if (sel) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
    }

    // Warp (C64 only — drives the 1541 warp-load trap) ----------------------
    if (activePresetType_ == "c64") {
        ImGui::SameLine();
        bool warp = drive1541_.warpEnabled();
        if (warp) {
            ImGui::PushStyleColor(ImGuiCol_Button, t.tintSelect);
            ImGui::PushStyleColor(ImGuiCol_Text,   t.accent);
        }
        if (ImGui::Button("Warp", { 0.0f, 30.0f })) {
            drive1541_.setWarpEnabled(!warp);
        }
        if (warp) ImGui::PopStyleColor(2);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Inject LOADed files straight into RAM, skipping the IEC bus");
    }

    // Right side ------------------------------------------------------------
    {
        const float rightW = 400.0f;
        ImGui::SameLine(ImGui::GetWindowWidth() - rightW);

        // Mode switch: Desk | Panels
        auto modeButton = [&](const char* label, UIMode m) {
            const bool on = (uiMode_ == m);
            if (on) {
                ImGui::PushStyleColor(ImGuiCol_Button,        t.accent);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, t.accent);
                ImGui::PushStyleColor(ImGuiCol_ButtonActive,  t.accent);
                ImGui::PushStyleColor(ImGuiCol_Text,          t.bg);
            }
            if (ImGui::Button(label, { 0.0f, 30.0f })) { uiMode_ = m; showMachines_ = false; }
            if (on) ImGui::PopStyleColor(4);
        };
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.0f, 0.0f));
        modeButton("Desk",   UIMode::Desk);
        ImGui::SameLine();
        modeButton("Panels", UIMode::Panels);
        ImGui::PopStyleVar();
        ImGui::SameLine(0.0f, 16.0f);

        if (keyboardCaptured_) {
            ui::StatusDot(t.ok, 4.0f);
            ImGui::SameLine(0.0f, 6.0f);
            ImGui::TextColored(t.ok, "keyboard captured");
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Ctrl+Shift+K releases the keyboard");
        } else {
            ImGui::TextDisabled("click the screen to type");
        }
        ImGui::SameLine(ImGui::GetWindowWidth() - 92.0f);
        if (toolButton("Full", "F11")) toggleFullscreen();
    }

    ImGui::End();
}

// ---------------------------------------------------------------------------
// Status bar
// ---------------------------------------------------------------------------

void Application::drawStatusBar() {
    if (!beginBar("##statusbar", kStatusH, true)) { ImGui::End(); return; }
    const ui::Palette& t = ui::theme();

    ImGui::SetCursorPosY((kStatusH - ImGui::GetTextLineHeight()) * 0.5f);
    ui::PushMono();

    const double effMHz = (cyclesPerFrame_ * 60.0) / 1'000'000.0;
    ImGui::TextDisabled("%.2f MHz", effMHz);
    ImGui::SameLine(0.0f, 20.0f);
    ImGui::TextDisabled("cycles %llu", (unsigned long long)cycleCount_);
    ImGui::SameLine(0.0f, 20.0f);
    ImGui::TextDisabled("PC %s", ui::hex16(machine_.cpu().getPC()).c_str());
    ImGui::SameLine(0.0f, 20.0f);
    if (emulatorRunning_) ImGui::TextColored(t.ok, "running");
    else                  ImGui::TextColored(t.warn, "paused");

    const std::string media = mountedMediaSummary();
    if (!media.empty()) {
        const float w = ImGui::CalcTextSize(media.c_str()).x;
        ImGui::SameLine(ImGui::GetWindowWidth() - w - 12.0f);
        ImGui::TextDisabled("%s", media.c_str());
    }

    ImGui::PopFont();
    ImGui::End();
}

// ---------------------------------------------------------------------------
// Dock area — everything between the toolbar and the status bar
// ---------------------------------------------------------------------------

void Application::drawDockSpace() {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 pos  { vp->WorkPos.x, vp->WorkPos.y + kToolbarH };
    const ImVec2 size { vp->WorkSize.x, vp->WorkSize.y - kToolbarH - kStatusH };

    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    ImGui::SetNextWindowViewport(vp->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::theme().bg);
    ImGui::Begin("##dockhost", nullptr,
                 kBarFlags | ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);

    const ImGuiID dockId = ImGui::GetID("MainDockSpace");
    ImGui::DockSpace(dockId, { 0.0f, 0.0f }, ImGuiDockNodeFlags_PassthruCentralNode);
    ImGui::End();
}

// ---------------------------------------------------------------------------
// Fullscreen — screen only, integer-scaled and centred on the theme background
// ---------------------------------------------------------------------------

void Application::drawFullscreenScreen() {
    updateScreenTexture();

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);
    ImGui::SetNextWindowViewport(vp->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 1));
    ImGui::Begin("##fullscreen", nullptr, kBarFlags | ImGuiWindowFlags_NoInputs);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);

    const auto info = machine_.screenInfo();
    if (info.width > 0 && info.height > 0 && screenTex_) {
        const float w = float(info.width), h = float(info.height);
        const float scale = std::max(1.0f, std::floor(std::min(vp->Size.x / w, vp->Size.y / h)));
        const ImVec2 sz { w * scale, h * scale };
        ImGui::SetCursorPos({ (vp->Size.x - sz.x) * 0.5f, (vp->Size.y - sz.y) * 0.5f });
        ImGui::Image(static_cast<ImTextureID>(screenTex_), sz);
    }

    // Brief exit hint after entering fullscreen.
    if (ImGui::GetTime() < fullscreenHintUntil_) {
        const char* hint = "F11 or Ctrl+Shift+F to leave fullscreen";
        const ImVec2 ts = ImGui::CalcTextSize(hint);
        const ImVec2 p  { (vp->Size.x - ts.x) * 0.5f - 12.0f, vp->Size.y - ts.y - 40.0f };
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p, { p.x + ts.x + 24.0f, p.y + ts.y + 12.0f },
                          ui::u32(ui::theme().panelAlt), 6.0f);
        dl->AddText({ p.x + 12.0f, p.y + 6.0f }, ui::u32(ui::theme().text), hint);
    }
    ImGui::End();

    keyboardCaptured_ = true;
}
