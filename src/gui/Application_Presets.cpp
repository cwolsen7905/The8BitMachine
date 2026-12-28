#include "Application.h"
#include "gui/FileDialog.h"
#include "gui/RomFinder.h"
#include "gui/ui/Widgets.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>

// ---------------------------------------------------------------------------
// How each preset looks in the shell. To add a machine: teach
// Machine::buildPreset about it, add presets/<type>.json, and add a row here
// and in kBootLooks (Application_Machines.cpp).
// ---------------------------------------------------------------------------

namespace {
    const PresetLook kPresetLooks[] = {
        { "c64", ui::Accent::C64, {
            { 0x0314, "IRQ-Vec" }, { 0x0316, "BRK-Vec" }, { 0x0318, "NMI-Vec" }, { 0x0330, "LOAD-Vec" },
            { 0xF4A5, "ILOAD" }, { 0xFF81, "CINT" }, { 0xFF84, "IOINIT" }, { 0xFF87, "RAMTAS" },
            { 0xFF8A, "RESTOR" }, { 0xFF8D, "VECTOR" }, { 0xFFD2, "CHROUT" }, { 0xFFD5, "LOAD" },
            { 0xFFE4, "GETIN" }, { 0xFFFA, "NMI" }, { 0xFFFC, "RESET" }, { 0xFFFE, "IRQ" } } },
        { "vic20", ui::Accent::Vic20, {
            { 0x0314, "IRQ-Vec" }, { 0x0318, "NMI-Vec" }, { 0x9000, "VIC" }, { 0x9110, "VIA1" },
            { 0x9120, "VIA2" }, { 0xFFD2, "CHROUT" }, { 0xFFD5, "LOAD" }, { 0xFFE4, "GETIN" },
            { 0xFFFA, "NMI" }, { 0xFFFC, "RESET" }, { 0xFFFE, "IRQ" } } },
        { "pet", ui::Accent::Pet, {
            { 0x0090, "IRQ-Vec" }, { 0x8000, "SCREEN" }, { 0xE810, "PIA1" }, { 0xE820, "PIA2" },
            { 0xE840, "VIA" }, { 0xFFD2, "CHROUT" }, { 0xFFD5, "LOAD" }, { 0xFFE4, "GETIN" },
            { 0xFFFA, "NMI" }, { 0xFFFC, "RESET" }, { 0xFFFE, "IRQ" } } },
        { "spectrum48", ui::Accent::Spectrum, {
            { 0x0000, "RESET" }, { 0x0010, "PRINT-A" }, { 0x0038, "IRQ" }, { 0x0066, "NMI" },
            { 0x4000, "BITMAP" }, { 0x5800, "ATTRS" } } },
        { "apple2e",    ui::Accent::AppleII,     {
            { 0xC000, "KBD" }, { 0xC010, "KBDSTRB" }, { 0xC030, "SPKR" }, { 0xC050, "GRAPHICS" },
            { 0xC051, "TEXT" }, { 0xC052, "FULLSCR" }, { 0xC053, "MIXED" }, { 0xC054, "PAGE1" },
            { 0xC055, "PAGE2" }, { 0xC056, "LORES" }, { 0xC057, "HIRES" }, { 0xC600, "BOOT6" },
            { 0xFC58, "HOME" }, { 0xFD0C, "RDKEY" }, { 0xFDED, "COUT" },
            { 0xFFFA, "NMI" }, { 0xFFFC, "RESET" }, { 0xFFFE, "IRQ" } } },
        { "apple2plus", ui::Accent::AppleIIPlus, {
            { 0xC000, "KBD" }, { 0xC010, "KBDSTRB" }, { 0xC030, "SPKR" }, { 0xC050, "GRAPHICS" },
            { 0xC051, "TEXT" }, { 0xC052, "FULLSCR" }, { 0xC053, "MIXED" }, { 0xC054, "PAGE1" },
            { 0xC055, "PAGE2" }, { 0xC056, "LORES" }, { 0xC057, "HIRES" }, { 0xC600, "BOOT6" },
            { 0xFC58, "HOME" }, { 0xFD0C, "RDKEY" }, { 0xFDED, "COUT" },
            { 0xFFFA, "NMI" }, { 0xFFFC, "RESET" }, { 0xFFFE, "IRQ" } } },
    };
} // namespace

// ---------------------------------------------------------------------------
// scanPresets — find all *.json files in presets/ next to the executable
// ---------------------------------------------------------------------------

void Application::scanPresets() {
    presets_.clear();

    char* basePath = SDL_GetBasePath();
    if (!basePath) return;
    const std::string presetsDir = std::string(basePath) + "presets";
    SDL_free(basePath);

    namespace fs = std::filesystem;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(presetsDir, ec)) {
        if (ec || entry.path().extension() != ".json") continue;

        std::ifstream f(entry.path());
        if (!f) continue;

        nlohmann::json root;
        try { root = nlohmann::json::parse(f); }
        catch (...) { continue; }

        PresetInfo info;
        info.path              = entry.path().string();
        info.name              = root.value("name", entry.path().stem().string());
        info.description       = root.value("description", "");
        info.presetType        = root.value("preset_type", "");
        info.cpu               = root.value("cpu", "");
        info.keyMatrixTranspose = root.value("key_matrix_transpose", false);

        if (root.contains("roms") && root["roms"].is_array()) {
            for (const auto& r : root["roms"]) {
                PresetRomEntry re;
                re.key         = r.value("key", "");
                re.label       = r.value("label", re.key);
                re.description = r.value("description", "");
                info.roms.push_back(std::move(re));
            }
        }

        presets_.push_back(std::move(info));
    }

    std::sort(presets_.begin(), presets_.end(),
        [](const PresetInfo& a, const PresetInfo& b){ return a.name < b.name; });
}

// ---------------------------------------------------------------------------
// drawPresetDialog — generic ROM picker driven by the active PresetInfo
// ---------------------------------------------------------------------------

void Application::drawPresetDialog() {
    if (activePresetIdx_ < 0 || activePresetIdx_ >= (int)presets_.size()) return;
    const PresetInfo& preset = presets_[activePresetIdx_];

    const std::string title = preset.name + " Preset";
    ImGui::SetNextWindowSize({ 500.0f, 0.0f }, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),
                            ImGuiCond_FirstUseEver, { 0.5f, 0.5f });

    if (!ImGui::Begin(title.c_str(), &showPresetDialog_,
                      ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::End();
        return;
    }

    if (!preset.description.empty()) {
        ImGui::TextWrapped("%s", preset.description.c_str());
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
    }

    // ROM browse rows — one per entry in preset.roms
    bool allReady = true;
    for (const auto& rom : preset.roms) {
        std::string& path = romPathsByPreset_[preset.presetType][rom.key];
        if (path.empty()) allReady = false;

        ImGui::TextUnformatted(rom.label.c_str());
        if (!rom.description.empty() && ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", rom.description.c_str());
        ImGui::SameLine(90.0f);
        ImGui::SetNextItemWidth(270.0f);
        char buf[512];
        std::strncpy(buf, path.c_str(), sizeof(buf) - 1);
        buf[sizeof(buf) - 1] = '\0';
        ImGui::PushID(rom.key.c_str());
        if (ImGui::InputText("##p", buf, sizeof(buf)))
            path = buf;
        ImGui::SameLine();
        if (ImGui::Button("Browse...")) {
            const std::string sel = FileDialog::openFile(
                ("Select " + rom.label).c_str(), {"bin", "rom", "prg", ""});
            if (!sel.empty()) path = sel;
        }
        ImGui::PopID();
    }

    // Keyboard matrix option (shown for C64 presets)
    if (preset.presetType == "c64") {
        ImGui::Spacing();
        ImGui::TextUnformatted("ROM target:");
        ImGui::SameLine();
        bool standard = !keyMatrixTranspose_;
        if (ImGui::RadioButton("Standard KERNAL", standard))  keyMatrixTranspose_ = false;
        ImGui::SameLine();
        if (ImGui::RadioButton("MEGA65 OpenROMs", !standard)) keyMatrixTranspose_ = true;
        ImGui::SameLine();
        ImGui::TextDisabled("(?)");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("MEGA65 OpenROMs use PA=rows/PB=cols (transposed vs stock KERNAL).");
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    if (!allReady) ImGui::BeginDisabled();
    const std::string btnLabel = "Power On";
    if (ImGui::Button(btnLabel.c_str(), { 180.0f, 0.0f }))
        if (buildActivePreset()) emulatorRun();
    if (!allReady) ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Find in a Folder...")) findRoms();

    if (!presetMsg_.empty()) {
        ui::StatusText(presetMsg_, presetError_);
    }

    ImGui::End();
}

// ---------------------------------------------------------------------------
// buildActivePreset — power up the machine chosen on the Machines screen
// ---------------------------------------------------------------------------

bool Application::buildActivePreset() {
    if (activePresetIdx_ < 0 || activePresetIdx_ >= (int)presets_.size()) return false;
    const PresetInfo& preset = presets_[activePresetIdx_];

    const MachineConfigResult result = machine_.buildPreset(
        preset.presetType, romPathsByPreset_[preset.presetType], keyMatrixTranspose_);
    presetMsg_   = result.message;
    presetError_ = !result.ok;
    if (!result.ok) return false;

    cyclesPerFrame_  = normalCyclesPerFrame();
    cycleCount_      = 0;
    emulatorRunning_ = false;
    allowRomEdit_    = false;
    rewirePeripherals(preset.presetType);
    drive1541_.reset();

    termPrint(result.message);
    termPrint(machine_.cpu().stateString());
    showPresetDialog_ = false;
    showMachines_     = false;
    return true;
}

// ---------------------------------------------------------------------------
// findRoms — let the user point at a folder and fill in every ROM we recognise
// ---------------------------------------------------------------------------

void Application::findRoms() {
    const std::string folder = FileDialog::openFolder();
    if (folder.empty()) return;
    const auto r = romfinder::scan(folder);

    std::string names;
    for (const auto& p : presets_) {
        const auto it = r.sets.find(p.presetType);
        if (it == r.sets.end()) continue;
        romPathsByPreset_[p.presetType] = it->second;
        names += (names.empty() ? "" : ", ") + p.name;
    }
    romScanMsg_ = names.empty()
        ? "No complete ROM sets found there. ROMs are recognised by content, so renamed files are fine, but unusual versions have to be picked by hand."
        : "Found ROMs for " + names + ".";
    if (r.stoppedEarly) romScanMsg_ += " The folder is large, so the search stopped early; try a smaller one if something is missing.";
    termPrint("[ROMs] " + romScanMsg_);
}

// ---------------------------------------------------------------------------
// rewirePeripherals — match the shell and the external devices to the machine.
// Called after a preset is built, a config is loaded or a session restored.
// ---------------------------------------------------------------------------

void Application::rewirePeripherals(const std::string& presetType) {
    peripherals_.clear();
    pendingProgram_.clear();
    activePresetType_ = presetType;
    activeMachineName_.clear();
    for (const auto& pi : presets_)
        if (pi.presetType == presetType) { activeMachineName_ = pi.name; break; }

    ui::Accent accent = ui::Accent::Custom;
    disasmLabels_.clear();
    if (presetType.empty()) disasmLabels_[Bus::CHAR_OUT_ADDR] = "CHAR_OUT";
    for (const auto& look : kPresetLooks) {
        if (look.presetType != presetType) continue;
        accent        = look.accent;
        disasmLabels_ = look.disasmLabels;
    }
    ui::setAccent(accent);
    memColorsDirty_ = true;
    joyPort_ = std::min(joyPort_, machine_.joystickPorts());
    joySent_ = joyKeys_ = 0;

    if (presetType == "apple2e" || presetType == "apple2plus")
        peripherals_.push_back(&machine_.diskII());

    if (presetType == "c64") {
        machine_.cia1().enableJoystickPorts();
        machine_.cia2().connectIEC(&drive1541_);
        peripherals_.push_back(&drive1541_);
        peripherals_.push_back(&machine_.epyxFastLoad());
        drive1541_.onWarpToggle = [this](bool) { armWarpLoad(); };
    }
    armWarpLoad();
}
