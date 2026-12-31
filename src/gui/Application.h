#pragma once

#include <SDL.h>
#include <imgui.h>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "emulator/core/IPeripheral.h"
#include "emulator/devices/Drive1541.h"

// One ROM slot required by a preset (e.g. KERNAL, BASIC, CHAR).
struct PresetRomEntry {
    std::string key;          // machine-readable id used as JSON key
    std::string label;        // display name shown in the dialog
    std::string description;  // tooltip / sub-label
};

// Metadata loaded from a bundled preset JSON file.
struct PresetInfo {
    std::string              name;
    std::string              description;
    std::string              presetType;   // see Machine::buildPreset
    std::string              path;         // absolute path to the .json file
    std::string              cpu;
    bool                     keyMatrixTranspose = false;
    std::vector<PresetRomEntry> roms;
};

#ifdef __APPLE__
#  include <OpenGL/gl3.h>
#else
#  include <SDL_opengl.h>
#endif

#include "emulator/core/IBusDevice.h"
#include "emulator/core/Machine.h"
#include "gui/ui/Theme.h"
#include "imgui_memory_editor.h"
#include <functional>

// ---------------------------------------------------------------------------
// PresetLook — what the shell adds to a preset built by Machine::buildPreset:
// its accent colour and the names shown in the disassembler. One entry per
// machine in kPresetLooks[] (Application_Presets.cpp).
// ---------------------------------------------------------------------------
struct PresetLook {
    std::string presetType;    // must match PresetInfo::presetType from JSON
    ui::Accent  accent;
    std::unordered_map<uint16_t, std::string> disasmLabels;
};

class Application {
public:
    Application();
    ~Application();

    bool init();
    void run();

    // the-8-bit-machine [--machine <preset>] [--view desk|command-center] [file]
    // Powers on a machine whose ROMs are already set up, and mounts or runs
    // the file on it. Call after init(). Unknown arguments are reported.
    void openFromCommandLine(int argc, char** argv);

private:
    // -----------------------------------------------------------------------
    // Window / context
    // -----------------------------------------------------------------------
    SDL_Window*        window_      = nullptr;
    SDL_GLContext      glContext_   = nullptr;
    SDL_AudioDeviceID  audioDevice_ = 0;
    bool               running_     = false;
    std::string        imguiIniPath_;   // persisted so the char* stays valid for ImGui
    GLuint             screenTex_   = 0;  // active screen texture
    int                screenTexW_  = 0;  // dimensions of the allocated texture
    int                screenTexH_  = 0;

    // -----------------------------------------------------------------------
    // Emulator — Machine owns CPU, Bus, and all devices
    // -----------------------------------------------------------------------
    Machine  machine_;
    bool     emulatorRunning_ = false;
    uint64_t cycleCount_      = 0;
    // Emulated cycles per 1/60 s of real time, whatever the display's refresh
    // rate. normalCyclesPerFrame() is the machine's real speed.
    int      cyclesPerFrame_  = 16'667;
    double   cycleDebt_       = 0.0;    // fraction of a cycle carried between frames
    Uint64   lastTick_        = 0;      // performance counter at the last update

    // Host arrow keys and game controllers stand in for a joystick. 0 = the
    // arrows are cursor keys; otherwise the port they drive.
    int                 joyPort_    = 0;
    uint8_t             joyKeys_    = 0;     // from the keyboard, Machine::setJoystick bits
    uint8_t             joySent_    = 0;
    SDL_GameController* controller_ = nullptr;
    bool                scanlines_  = false;

    // -----------------------------------------------------------------------
    // Peripherals — external devices (drives, etc.)
    // -----------------------------------------------------------------------
    Drive1541                     drive1541_{ 8 };
    std::vector<IPeripheral*>     peripherals_;

    // -----------------------------------------------------------------------
    // Breakpoints
    // -----------------------------------------------------------------------
    std::unordered_set<uint16_t> breakpoints_;
    char bpAddInput_[5]   = "";

    // -----------------------------------------------------------------------
    // Watchpoints
    // -----------------------------------------------------------------------
    struct Watchpoint {
        uint16_t addr    = 0;
        bool     onRead  = true;
        bool     onWrite = true;
    };
    std::vector<Watchpoint> watchpoints_;
    bool     showWatchpoints_    = false;
    char     wpAddInput_[5]      = "";
    bool     watchpointHit_      = false;
    uint16_t watchpointHitAddr_  = 0;
    bool     watchpointHitWrite_ = false;


    // -----------------------------------------------------------------------
    // Bundled presets — scanned from presets/ at startup
    // -----------------------------------------------------------------------
    std::vector<PresetInfo>              presets_;
    int                                  activePresetIdx_  = -1;  // preset being configured
    bool                                 showPresetDialog_ = false;
    // ROM file paths remembered per preset type: presetType → (rom key → path).
    // Persisted in the session so a machine whose ROMs were supplied once can
    // be powered on again from the Machines screen without re-browsing.
    std::unordered_map<std::string,
        std::unordered_map<std::string, std::string>> romPathsByPreset_;

    // Shell mode: Desk (nostalgia front) or Panels (the dockable tool
    // windows — becomes Command Center in a later phase).
    enum class UIMode { Desk, CommandCenter };
    UIMode uiMode_    = UIMode::Desk;
    int    deskScale_ = 0;          // 0 = fit, else integer scale

    // Command Center layout: split ratios and the selected debug tab.
    float ccSplitX_   = 0.74f;      // left area | Machine pane
    float ccSplitY_   = 0.64f;      // top row   | bottom row
    int   ccDebugTab_ = 0;          // 0 disassembly, 1 memory, 2 breaks
    int   ccChipTab_  = 0;          // selected tab in the Chips pane
    int   ccMachineTab_ = 0;        // 0 map, 1 parts

    // Machines launch screen
    bool                     showMachines_ = false;
    std::vector<std::string> recentConfigs_;   // most recent first, max 6

    // -----------------------------------------------------------------------
    // UI visibility toggles
    // -----------------------------------------------------------------------
    bool keyboardCaptured_  = false;   // true while SDL key events go to the machine
    bool releaseCaptureRequest_ = false;   // Ctrl+Shift+K: drop Screen focus next frame
    bool fullscreen_        = false;   // F11: only the screen is drawn
    double fullscreenHintUntil_ = 0.0; // ImGui time until which the exit hint is shown

    // Name of the machine shown in the shell ("Commodore 64", "Custom machine").
    std::string activeMachineName_;
    std::string activePresetType_;
    bool allowRomEdit_  = false;
    bool memColorsDirty_ = true;
    ImU32 memRegionColors_[0x10000] = {};

    // -----------------------------------------------------------------------
    // Keyboard matrix state (shared by C64 and Spectrum inject panels)
    // -----------------------------------------------------------------------
    std::string lastKeyName_;
    int         lastKeyCol_ = -1;
    int         lastKeyRow_ = -1;

    // When true, col and row are swapped before calling setKey — required for
    // MEGA65 OpenROMs which wire PA=rows/PB=cols (opposite of stock C64 KERNAL).
    bool keyMatrixTranspose_ = false;

    // -----------------------------------------------------------------------
    // Disassembler
    // -----------------------------------------------------------------------
    bool     disasmFollowPC_  = true;
    uint16_t disasmViewAddr_  = 0x0200;
    char     disasmGotoInput_[5] = "0200";
    std::unordered_map<uint16_t, std::string> disasmLabels_;

    // -----------------------------------------------------------------------
    // Memory viewer
    // -----------------------------------------------------------------------
    MemoryEditor memEditor_;
    bool         memViewFollowPC_ = false;

    // -----------------------------------------------------------------------
    // Machine Designer
    // -----------------------------------------------------------------------
    struct DesignerMsg {
        std::string text;
        bool        isErr = false;
        void setOk(std::string s)  { text = std::move(s); isErr = false; }
        void setErr(std::string s) { text = std::move(s); isErr = true;  }
        void clear()               { text.clear(); isErr = false; }
        bool empty() const         { return text.empty(); }
    };

    int         designerSelected_   = -1;  // selected bus entry (inspector)
    int         designerPart_       = 0;   // selected row in the Parts list
    int         designerAddDevIdx_  = 0;
    char        designerAddStart_[5]{};
    char        designerAddEnd_[5]{};
    std::string designerAddError_;  // add-device error (simple string; shown only in red)

    // ROM loading
    char        designerRomStart_[5]{};
    DesignerMsg designerRomMsg_;

    // Banked RAM
    char        designerBankStart_[5]{};
    char        designerBankEnd_[5]{};
    char        designerBankSelAddr_[5]{};
    char        designerBankCount_[4]{};
    DesignerMsg designerBankMsg_;

    // Preset dialog status message
    std::string presetMsg_;
    bool        presetError_ = false;
    std::string romScanMsg_;            // result of the last ROM search

    // Switchable Region
    char        designerSRStart_[5]{};
    char        designerSREnd_[5]{};
    DesignerMsg designerSRMsg_;

    // Bank Controller
    char        designerBCAddr_[5]{};
    DesignerMsg designerBCMsg_;

    // Inline address editing
    int         designerEditRow_    = -1;
    int         designerEditCol_    = -1;  // 0=start, 1=end
    char        designerEditBuf_[5]{};
    bool        designerEditFocus_  = false;

    // When the user leaves an address field with an invalid value, we persist
    // the typed text here so it stays visible in red and pre-fills on re-entry.
    int         designerInvalidRow_ = -1;
    int         designerInvalidCol_ = -1;
    char        designerInvalidBuf_[5]{};

    // -----------------------------------------------------------------------
    // Terminal
    // -----------------------------------------------------------------------
    std::vector<std::string> termLines_;
    bool                     termScrollToBottom_ = false;
    char                     termInput_[256];

    // Modal dialog state ----------------------------------------------------
    std::string              errorPopupMsg_;     // non-empty → error modal shown
    std::string              confirmMsg_;        // non-empty → confirm modal shown
    std::function<void()>    confirmAction_;     // run when confirm is accepted

    // Line buffer for characters arriving from the CPU via CHAR_OUT ($F000).
    std::string              ioLineBuf_;

    // -----------------------------------------------------------------------
    // Private methods
    // -----------------------------------------------------------------------
    void processEvents();
    void render();

    static constexpr float kToolbarH = 44.0f;
    static constexpr float kStatusH  = 26.0f;

    struct SpeedPreset { const char* label; double factor; };
    int  normalCyclesPerFrame() const { return int(machine_.clockHz() / 60.0 + 0.5); }
    int  cyclesFor(const SpeedPreset& p) const { return int(normalCyclesPerFrame() * p.factor + 0.5); }
    void runForElapsedTime();
    bool stepMachine();                 // one cycle, drive included; false if the CPU was held
    void sendJoystick();
    ImVec2 screenSize() const;          // picture size in square pixels
    void drawScanlines(ImVec2 topLeft, ImVec2 size);
    void drawJoystickPicker();
    void findRoms();                    // choose a folder and look for ROMs in it
    void runProgram(const std::string& path);   // .prg on a Commodore
    void armWarpLoad();
    std::string pendingProgram_;    // .prg waiting for BASIC to finish starting
    void applySavedSpeed(const MachineConfigResult& r);
    static const SpeedPreset kSpeedPresets[];
    static const int         kSpeedPresetCount;

    void drawMenuBar();
    void drawMachines();                        // launch screen over the dock area
    void drawDesk();                            // Desk mode over the dock area
    void drawDeskMonitor(float maxW, float maxH);
    float deskEffectiveScale(float availW, float availH, float sw, float sh) const;
    void drawDeskPeripheral(IPeripheral* p);
    bool presetRomsReady(const PresetInfo& p) const;
    void powerOnPreset(int presetIdx);
    void openPresetSetup(int presetIdx);
    void loadMachineConfig(const std::string& path);
    void newMachine();          // blank default map, custom accent
    void pushRecentConfig(const std::string& path);
    void drawToolbar();
    void drawStatusBar();
    void drawFullscreenScreen();
    void toggleFullscreen();
    void emulatorRun();
    void emulatorPause();
    void updateScreenTexture();
    std::string mountedMediaSummary() const;
    void drawPeripheralsMenu();
    void drawPeripheralEntry(IPeripheral* p);      // one peripheral's menu row
    void mountDriveImage(IPeripheral* p, const std::string& path);
    void ejectMedia(IPeripheral* p);
    void browseMedia(IPeripheral* p);
    void handleDroppedFile(const std::string& path);
    void rewirePeripherals(const std::string& presetType);
    void updateKeyboardCaptureFromImage();
    void drawScreenContent();
    void drawLogContent();
    void drawCpuContent();
    void drawDisasmContent();
    void drawBreakpointsContent();
    void drawWatchpointsContent();
    void rebuildMemRegionColors();
    void drawMemoryContent();
    void drawDesignerMapTab();
    void drawDesignerPartsTab();
    void drawDesignerMapBar(float height);
    void drawDesignerInspector();
    void drawC64KeyMatrixContent();
    void drawSpectrumKeyMatrixContent();

    // Command Center (Application_CommandCenter.cpp)
    void drawCommandCenter();
    void drawCCDebugPane();
    void drawCCBottomPane();
    void drawCCCpuStrip();
    void drawCCMachinePane();
    void drawDesignerCpuSection();
    void drawDesignerDeviceTable(int& removeIdx, int& moveFrom, int& moveTo);
    void drawDesignerContainedDevices();
    void drawDesignerAddDevice();
    void drawDesignerLoadRom();
    void drawDesignerAddBankedRam();
    void drawDesignerAddSwitchableRegion();
    void drawDesignerAddBankController();

    void termPrint(const std::string& line);

    // Modal dialogs ---------------------------------------------------------
    void showError(const std::string& msg);                 // queue an error modal
    void confirm(const std::string& msg, std::function<void()> onYes);
    void drawModals();                                      // render queued popups

    void emulatorStep();
    void emulatorReset();
    void loadRomDialog();
    void saveMachineConfigDialog();
    void loadMachineConfigDialog();
    void scanPresets();
    std::string sessionFilePath() const;
    void        saveUIState(const std::string& path);
    void        loadUIState(const std::string& path);
    void drawPresetDialog();
    bool buildActivePreset();   // true when the machine was built

    // Shared key-matrix cell renderer used by both keyboard injectors.
    enum class KeyCellEvent { None, Pressed, Released };
    KeyCellEvent drawKeyCell(const char* label, const std::string& idSuffix,
                             bool held, bool isLast, const ImVec2& size);
};
