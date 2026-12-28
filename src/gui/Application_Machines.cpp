#include "Application.h"
#include "gui/ui/Theme.h"
#include "gui/ui/Widgets.h"

#include <algorithm>
#include <filesystem>

// ---------------------------------------------------------------------------
// Machines — the launch screen. One card per bundled preset showing ROM
// readiness and a Power On button, a "Design your own" card, and a row of
// recently used machine configs. Drawn over the dock area instead of the
// panels while showMachines_ is true.
// ---------------------------------------------------------------------------

namespace {

constexpr float kCardW     = 250.0f;
constexpr float kCardH     = 312.0f;
constexpr float kCardGap   = 16.0f;
constexpr float kThumbH    = 112.0f;

// Stand-in artwork for machines that are not currently running: the boot
// screen's own palette and first line. The active machine shows its live
// framebuffer instead.
struct BootLook { const char* type; ImU32 bg; ImU32 border; ImU32 fg; const char* text; };
const BootLook kBootLooks[] = {
    { "c64",        IM_COL32(0x40,0x31,0x8D,255), IM_COL32(0x78,0x69,0xC4,255), IM_COL32(0x9F,0x90,0xE6,255), "38911 BASIC BYTES FREE" },
    { "vic20",      IM_COL32(0xFF,0xFF,0xFF,255), IM_COL32(0x4D,0xF0,0xFF,255), IM_COL32(0x1A,0x34,0xFF,255), "3583 BYTES FREE" },
    { "pet",        IM_COL32(0x04,0x10,0x08,255), IM_COL32(0x04,0x10,0x08,255), IM_COL32(0x55,0xFF,0x88,255), "*** COMMODORE BASIC ***" },
    { "apple2plus", IM_COL32(0x00,0x00,0x00,255), IM_COL32(0x00,0x00,0x00,255), IM_COL32(0xFF,0xFF,0xFF,255), "APPLE ][" },
    { "spectrum48", IM_COL32(0xD7,0xD7,0xD7,255), IM_COL32(0xCD,0xCD,0xCD,255), IM_COL32(0x00,0x00,0x00,255), "(c) 1982 Sinclair Research Ltd" },
    { "apple2e",    IM_COL32(0x00,0x00,0x00,255), IM_COL32(0x00,0x00,0x00,255), IM_COL32(0xFF,0xFF,0xFF,255), "Apple //e" },
};

const BootLook* bootLook(const std::string& type) {
    for (const auto& b : kBootLooks)
        if (type == b.type) return &b;
    return nullptr;
}

std::string baseName(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    std::string b = (slash == std::string::npos) ? path : path.substr(slash + 1);
    const size_t dot = b.rfind('.');
    if (dot != std::string::npos && dot > 0) b.erase(dot);
    return b;
}

} // namespace

// ---------------------------------------------------------------------------

bool Application::presetRomsReady(const PresetInfo& p) const {
    if (p.roms.empty()) return true;
    auto it = romPathsByPreset_.find(p.presetType);
    if (it == romPathsByPreset_.end()) return false;
    std::error_code ec;
    for (const auto& rom : p.roms) {
        auto r = it->second.find(rom.key);
        if (r == it->second.end() || r->second.empty()) return false;
        if (!std::filesystem::exists(r->second, ec)) return false;
    }
    return true;
}

void Application::openPresetSetup(int presetIdx) {
    if (presetIdx < 0 || presetIdx >= (int)presets_.size()) return;
    activePresetIdx_    = presetIdx;
    showPresetDialog_   = true;
    keyMatrixTranspose_ = presets_[presetIdx].keyMatrixTranspose;
    presetMsg_.clear();
    for (const auto& r : presets_[presetIdx].roms)
        romPathsByPreset_[presets_[presetIdx].presetType].try_emplace(r.key, "");
}

void Application::powerOnPreset(int presetIdx) {
    if (presetIdx < 0 || presetIdx >= (int)presets_.size()) return;
    activePresetIdx_    = presetIdx;
    keyMatrixTranspose_ = presets_[presetIdx].keyMatrixTranspose;
    presetMsg_.clear();
    if (buildActivePreset()) {
        emulatorRun();
    } else {
        // Build failed (a ROM moved, wrong size …) — show why and fall back
        // to the setup dialog.
        showError(presetMsg_);
        showPresetDialog_ = true;
    }
}

// ---------------------------------------------------------------------------

void Application::drawMachines() {
    const ui::Palette& t = ui::theme();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 pos  { vp->WorkPos.x, vp->WorkPos.y + kToolbarH };
    const ImVec2 size { vp->WorkSize.x, vp->WorkSize.y - kToolbarH - kStatusH };

    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    ImGui::SetNextWindowViewport(vp->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(48.0f, 36.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, t.bg);
    ImGui::Begin("##machines", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                 ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking |
                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                 ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);

    // Heading ---------------------------------------------------------------
    ImGui::PushFont(ui::fontUIBold());
    const float headingY = ImGui::GetCursorPosY();
    ImGui::SetWindowFontScale(1.6f);
    ImGui::TextUnformatted("Which machine did you have?");
    ImGui::SetWindowFontScale(1.0f);
    ImGui::PopFont();
    ui::TextMuted("Power one on, or build one that never existed.");
    {
        const char* label = "Find ROMs...";
        const float w = ImGui::CalcTextSize(label).x + 28.0f;
        const ImVec2 below = ImGui::GetCursorPos();
        ImGui::SetCursorPos({ ImGui::GetContentRegionMax().x - w, headingY + 6.0f });
        if (ImGui::Button(label, { w, 30.0f })) findRoms();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Choose a folder; ROMs are recognised by their contents,\nso it doesn't matter what the files are called.");
        ImGui::SetCursorPos(below);
    }
    if (!romScanMsg_.empty()) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(romScanMsg_.c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::Dummy({ 0.0f, 16.0f });

    // Cards -----------------------------------------------------------------
    const float availW = ImGui::GetContentRegionAvail().x;
    const int   cols   = std::max(1, int((availW + kCardGap) / (kCardW + kCardGap)));
    const int   nCards = int(presets_.size()) + 1;

    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 16.0f));

    for (int i = 0; i < nCards; ++i) {
        if (i % cols != 0) ImGui::SameLine(0.0f, kCardGap);
        else if (i > 0)    ImGui::Dummy({ 0.0f, kCardGap - ImGui::GetStyle().ItemSpacing.y * 2.0f });
        const bool isDesign = (i == int(presets_.size()));
        const PresetInfo* preset = isDesign ? nullptr : &presets_[i];
        const bool isActive = preset && !activePresetType_.empty()
                              && preset->presetType == activePresetType_;

        ImGui::PushID(i);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, t.panelAlt);
        ImGui::PushStyleColor(ImGuiCol_Border, isActive ? t.accent : t.borderStrong);
        ImGui::BeginChild("card", { kCardW, kCardH }, ImGuiChildFlags_Borders);
        ImGui::PopStyleColor(2);

        if (isDesign) {
            // Design-your-own card --------------------------------------------
            ImGui::Dummy({ 0.0f, kThumbH * 0.35f });
            ImGui::PushFont(ui::fontUIBold());
            ImGui::SetWindowFontScale(1.15f);
            ImGui::TextUnformatted("Design your own");
            ImGui::SetWindowFontScale(1.0f);
            ImGui::PopFont();
            ImGui::PushTextWrapPos(0.0f);
            ui::TextMuted("Pick a CPU, wire the chips, write the ROM.");
            ImGui::PopTextWrapPos();
            ImGui::SetCursorPosY(kCardH - 16.0f - 32.0f);
            if (ImGui::Button("Open Designer", { -1.0f, 32.0f })) {
                confirm("Start a new machine? The current address map and CPU "
                        "state will be cleared.", [this] {
                    newMachine();
                    uiMode_ = UIMode::CommandCenter;
                });
            }
        } else {
            // Preset card -----------------------------------------------------
            // Thumbnail: live framebuffer when this machine is running, else
            // a palette stand-in.
            {
                const ImVec2 p0 = ImGui::GetCursorScreenPos();
                const float  w  = ImGui::GetContentRegionAvail().x;
                const ImVec2 p1 { p0.x + w, p0.y + kThumbH };
                ImDrawList* dl = ImGui::GetWindowDrawList();
                const BootLook* look = bootLook(preset->presetType);

                if (isActive && screenTex_) {
                    updateScreenTexture();
                    dl->AddRectFilled(p0, p1, IM_COL32(0, 0, 0, 255), 8.0f);
                    if (machine_.screenInfo().width > 0) {
                        const float sw = screenSize().x, sh = screenSize().y;
                        const float sc = std::min(w / sw, kThumbH / sh);
                        const ImVec2 sz { sw * sc, sh * sc };
                        const ImVec2 o  { p0.x + (w - sz.x) * 0.5f, p0.y + (kThumbH - sz.y) * 0.5f };
                        dl->AddImageRounded(static_cast<ImTextureID>(screenTex_), o,
                                            { o.x + sz.x, o.y + sz.y }, { 0, 0 }, { 1, 1 },
                                            IM_COL32_WHITE, 6.0f);
                    }
                } else if (look) {
                    dl->AddRectFilled(p0, p1, look->border, 8.0f);
                    dl->AddRectFilled({ p0.x + 12.0f, p0.y + 12.0f }, { p1.x - 12.0f, p1.y - 12.0f }, look->bg, 4.0f);
                    ImGui::PushFont(ui::fontMono());
                    const ImVec2 ts = ImGui::CalcTextSize(look->text);
                    dl->AddText({ p0.x + (w - ts.x) * 0.5f, p0.y + (kThumbH - ts.y) * 0.5f }, look->fg, look->text);
                    ImGui::PopFont();
                } else {
                    dl->AddRectFilled(p0, p1, ui::u32(t.control), 8.0f);
                }
                ImGui::Dummy({ w, kThumbH });
            }
            ImGui::Dummy({ 0.0f, 6.0f });

            ImGui::PushFont(ui::fontUIBold());
            ImGui::SetWindowFontScale(1.15f);
            ImGui::TextUnformatted(preset->name.c_str());
            ImGui::SetWindowFontScale(1.0f);
            ImGui::PopFont();

            // Description gets the lines that fit between the name and the
            // footer; anything longer ends in an ellipsis with the full text
            // on hover.
            {
                const float footerY = kCardH - 16.0f - 32.0f - 24.0f;
                const float descH   = footerY - ImGui::GetCursorPosY() - 6.0f;
                const int   lines   = std::max(1, int(descH / ImGui::GetTextLineHeightWithSpacing()));
                const ImVec2 a = ImGui::GetCursorScreenPos();
                const bool cut = ui::TextWrappedClamped(preset->description.c_str(), lines, t.textMuted);
                const ImVec2 b { a.x + ImGui::GetContentRegionAvail().x, ImGui::GetCursorScreenPos().y };
                if (cut && ImGui::IsMouseHoveringRect(a, b))
                    ImGui::SetTooltip("%s", preset->description.c_str());
            }

            const bool ready = presetRomsReady(*preset);
            ImGui::SetCursorPosY(kCardH - 16.0f - 32.0f - 24.0f);
            if (isActive) {
                ui::StatusDot(t.accent); ImGui::SameLine(0.0f, 6.0f);
                ImGui::TextColored(t.accent, emulatorRunning_ ? "Running now" : "Paused");
            } else if (ready) {
                ui::StatusDot(t.ok); ImGui::SameLine(0.0f, 6.0f);
                ImGui::TextColored(t.ok, "ROMs ready");
            } else {
                const int n = int(preset->roms.size());
                ui::StatusDot(t.warn); ImGui::SameLine(0.0f, 6.0f);
                ImGui::TextColored(t.warn, "Needs %d ROM%s", n, n == 1 ? "" : "s");
            }

            ImGui::SetCursorPosY(kCardH - 16.0f - 32.0f);
            if (isActive) {
                if (ImGui::Button("Back to machine", { -1.0f, 32.0f }))
                    showMachines_ = false;
            } else if (ready) {
                ImGui::PushStyleColor(ImGuiCol_Button,        t.accent);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, t.accent);
                ImGui::PushStyleColor(ImGuiCol_ButtonActive,  t.accent);
                ImGui::PushStyleColor(ImGuiCol_Text,          t.bg);
                if (ImGui::Button("Power On", { -1.0f, 32.0f })) powerOnPreset(i);
                ImGui::PopStyleColor(4);
            } else {
                if (ImGui::Button("Set up ROMs", { -1.0f, 32.0f })) openPresetSetup(i);
            }
        }

        ImGui::EndChild();
        ImGui::PopID();
    }
    ImGui::PopStyleVar(3);

    // Recent ----------------------------------------------------------------
    if (!recentConfigs_.empty()) {
        ImGui::Dummy({ 0.0f, 24.0f });
        ui::SectionHeader("Recent");
        ImGui::Spacing();
        int removeIdx = -1;
        for (int i = 0; i < (int)recentConfigs_.size(); ++i) {
            const std::string& path = recentConfigs_[i];
            std::error_code ec;
            const bool exists = std::filesystem::exists(path, ec);
            if (i > 0) ImGui::SameLine(0.0f, 10.0f);
            ImGui::PushID(1000 + i);
            if (!exists) ImGui::BeginDisabled();
            if (ImGui::Button(baseName(path).c_str(), { 0.0f, 30.0f }))
                loadMachineConfig(path);
            if (!exists) ImGui::EndDisabled();
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s%s", path.c_str(), exists ? "" : "  (missing)");
            if (ImGui::BeginPopupContextItem("recent_ctx")) {
                if (ImGui::MenuItem("Remove from Recent")) removeIdx = i;
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
        if (removeIdx >= 0)
            recentConfigs_.erase(recentConfigs_.begin() + removeIdx);
    }

    ImGui::End();
}
