#include "Application.h"
#include "emulator/core/ICPU.h"
#include "emulator/devices/EpyxFastLoad.h"
#include "emulator/devices/SID6581.h"
#include "emulator/devices/VIC6566.h"
#include "gui/FileDialog.h"
#include "gui/ui/Theme.h"
#include "gui/ui/Widgets.h"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <nlohmann/json.hpp>

#include <imgui_impl_sdl2.h>
#include <imgui_impl_opengl3.h>
#include <SDL_image.h>

#ifdef __APPLE__
#  include <OpenGL/gl3.h>
#else
#  include <SDL_opengl.h>
#endif

#include <cctype>
#include <cstdio>
#include <cstring>

static constexpr const char* kAppVersion = "v0.32.0";

// ---------------------------------------------------------------------------
// Construction / destruction
// ---------------------------------------------------------------------------

Application::Application() {
    std::memset(termInput_, 0, sizeof(termInput_));

    memEditor_.UserData = this;

    memEditor_.ReadFn = [](const ImU8* /*mem*/, size_t off, void* ud) -> ImU8 {
        return static_cast<Application*>(ud)->machine_.bus().read(static_cast<uint16_t>(off));
    };
    memEditor_.WriteFn = [](ImU8* /*mem*/, size_t off, ImU8 d, void* ud) {
        static_cast<Application*>(ud)->machine_.bus().write(static_cast<uint16_t>(off), d);
    };
    memEditor_.BgColorFn = [](const ImU8* /*mem*/, size_t off, void* ud) -> ImU32 {
        auto* app = static_cast<Application*>(ud);
        const uint16_t addr = static_cast<uint16_t>(off);
        if (addr == app->machine_.cpu().getPC()) return ui::u32(ui::theme().tintPc);
        return app->memRegionColors_[addr];
    };

    machine_.bus().onAccess = [this](uint16_t addr, bool isWrite) {
        if (watchpointHit_) return;
        for (const auto& wp : watchpoints_) {
            if (wp.addr == addr && ((isWrite && wp.onWrite) || (!isWrite && wp.onRead))) {
                watchpointHit_      = true;
                watchpointHitAddr_  = addr;
                watchpointHitWrite_ = isWrite;
                return;
            }
        }
    };
}

Application::~Application() {
    if (audioDevice_) SDL_CloseAudioDevice(audioDevice_);
    if (screenTex_) glDeleteTextures(1, &screenTex_);

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL2_Shutdown();
    ImGui::DestroyContext();

    if (glContext_) SDL_GL_DeleteContext(glContext_);
    if (window_)    SDL_DestroyWindow(window_);
    SDL_Quit();
}

// ---------------------------------------------------------------------------
// Initialisation
// ---------------------------------------------------------------------------

bool Application::init() {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_AUDIO) != 0) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return false;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS,        0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,   24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE,  8);

    window_ = SDL_CreateWindow(
        "The 8-Bit Machine  |  Machine Designer",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        1280, 800,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI
    );
    if (!window_) {
        std::fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        return false;
    }

    // Set window icon from assets/icon.png next to the executable
    if (char* base = SDL_GetBasePath()) {
        std::string iconPath = std::string(base) + "assets/icon.png";
        SDL_free(base);
        if (SDL_Surface* icon = IMG_Load(iconPath.c_str())) {
            SDL_SetWindowIcon(window_, icon);
            SDL_FreeSurface(icon);
        }
    }

    SDL_EventState(SDL_DROPFILE, SDL_ENABLE);

    glContext_ = SDL_GL_CreateContext(window_);
    if (!glContext_) {
        std::fprintf(stderr, "SDL_GL_CreateContext: %s\n", SDL_GetError());
        return false;
    }
    SDL_GL_MakeCurrent(window_, glContext_);
    SDL_GL_SetSwapInterval(1);  // vsync

    // --- ImGui ---
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    {
        char* prefPath = SDL_GetPrefPath("the8bitmachine", "The8BitMachine");
        if (prefPath) {
            imguiIniPath_ = std::string(prefPath) + "imgui_layout.ini";
            SDL_free(prefPath);
        } else {
            imguiIniPath_ = "imgui_layout.ini";
        }
    }
    io.IniFilename = imguiIniPath_.c_str();

    ui::applyTheme();

    // Bundled fonts, rasterised at the framebuffer scale so HiDPI stays crisp.
    {
        int winW = 1, fbW = 1;
        SDL_GetWindowSize(window_, &winW, nullptr);
        SDL_GL_GetDrawableSize(window_, &fbW, nullptr);
        const float dpiScale = (winW > 0) ? float(fbW) / float(winW) : 1.0f;
        char* base = SDL_GetBasePath();
        ui::loadFonts(base ? base : "", dpiScale);
        if (base) SDL_free(base);
    }

    ImGui_ImplSDL2_InitForOpenGL(window_, glContext_);
    ImGui_ImplOpenGL3_Init("#version 330");

    // --- Screen texture — sized to the initial screen (VIC); recreated on preset change ---
    {
        auto info = machine_.screenInfo();
        screenTexW_ = info.width;
        screenTexH_ = info.height;
        glGenTextures(1, &screenTex_);
        glBindTexture(GL_TEXTURE_2D, screenTex_);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA,
                     screenTexW_, screenTexH_,
                     0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    // --- Wire machine callbacks ---
    machine_.setCharOutCallback([this](uint8_t c) {
        if (c == '\r') return;
        if (c == '\n') {
            termPrint(ioLineBuf_.empty() ? "" : ioLineBuf_);
            ioLineBuf_.clear();
        } else {
            ioLineBuf_ += static_cast<char>(c);
        }
    });

    machine_.setIRQCallback([this]() { machine_.cpu().irq(); });
    machine_.setNMICallback([this]() { machine_.cpu().nmi(); });

    // --- SDL audio: mono float32 at 44100 Hz, 512-sample callback ---
    SDL_AudioSpec want{};
    want.freq     = 44100;
    want.format   = AUDIO_F32SYS;
    want.channels = 1;
    want.samples  = 512;
    want.callback = [](void* ud, Uint8* stream, int len) {
        static_cast<SID6581*>(ud)->generateSamples(
            reinterpret_cast<float*>(stream), len / sizeof(float), 44100.0f);
    };
    want.userdata = &machine_.sid();

    SDL_AudioSpec have{};
    audioDevice_ = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (!audioDevice_)
        std::fprintf(stderr, "SDL_OpenAudioDevice: %s\n", SDL_GetError());
    else
        SDL_PauseAudioDevice(audioDevice_, 0);  // start playing immediately

    emulatorReset();
    scanPresets();

    // Restore last session if one was saved. The Machines screen is always
    // the first thing shown; a restored machine appears on its card as
    // "Running now" with a Back to machine button.
    showMachines_ = true;
    {
        const std::string sessionPath = sessionFilePath();
        if (!sessionPath.empty()) {
            const auto result = machine_.loadConfig(sessionPath);
            if (result.ok) {
                if (result.hasPreset) {
                    keyMatrixTranspose_ = result.keyMatrixTranspose;
                    rewirePeripherals(result.presetType);
                } else {
                    machine_.reset();
                }
                if (result.cyclesPerFrame > 0)
                    cyclesPerFrame_ = result.cyclesPerFrame;
                cycleCount_ = 0;
            }
            loadUIState(sessionPath);
        }
    }

    running_ = true;
    return true;
}

// ---------------------------------------------------------------------------
// Main loop
// ---------------------------------------------------------------------------

void Application::run() {
    while (running_) {
        processEvents();

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        ImGui::NewFrame();

        render();

        ImGui::Render();
        const ImGuiIO& io = ImGui::GetIO();
        glViewport(0, 0, static_cast<int>(io.DisplaySize.x), static_cast<int>(io.DisplaySize.y));
        { const ImVec4& bg = ui::theme().bg; glClearColor(bg.x, bg.y, bg.z, 1.0f); }
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        SDL_GL_SwapWindow(window_);
    }

    // Save session on clean exit
    const std::string sessionPath = sessionFilePath();
    if (!sessionPath.empty()) {
        machine_.saveConfig(sessionPath, cyclesPerFrame_);
        saveUIState(sessionPath);
    }
}

// ---------------------------------------------------------------------------
// Event handling  +  per-frame emulator tick
// ---------------------------------------------------------------------------

void Application::processEvents() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        ImGui_ImplSDL2_ProcessEvent(&e);

        if (e.type == SDL_QUIT)
            running_ = false;

        if (e.type == SDL_DROPFILE && e.drop.file) {
            handleDroppedFile(e.drop.file);
            SDL_free(e.drop.file);
        }

        if (e.type == SDL_WINDOWEVENT &&
            e.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
            machine_.clearKeys();

        if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) {
            const SDL_Keycode sym     = e.key.keysym.sym;
            const bool        pressed = (e.type == SDL_KEYDOWN);

            const Uint16 mod = e.key.keysym.mod;
            const bool ctrlShift = (mod & KMOD_CTRL) && (mod & KMOD_SHIFT);

            // Shell shortcuts — always available, never reach the machine.
            // F11, or Ctrl+Shift+F on hosts where the OS owns F11 (macOS
            // binds it to Show Desktop by default).
            if (pressed && (sym == SDLK_F11 || (ctrlShift && sym == SDLK_f))) {
                toggleFullscreen();
                continue;
            }
            if (pressed && ctrlShift && sym == SDLK_k) {
                releaseCaptureRequest_ = true;
                machine_.clearKeys();
                continue;
            }

            // F5/F6 are also C64 keyboard keys — only fire emulator action
            // when keyboard is NOT captured so they aren't consumed twice.
            if (pressed && !keyboardCaptured_) {
                switch (sym) {
                    case SDLK_F5: emulatorRun();   break;
                    case SDLK_F6: emulatorPause(); break;
                    default: break;
                }
            }
            // F8 / F10 are not C64 keys — always available
            if (pressed) {
                switch (sym) {
                    case SDLK_F8:  emulatorReset();  break;
                    case SDLK_F10: emulatorStep();   break;
                    default: break;
                }
            }

            // Route to the active machine's keyboard matrix while captured.
            if (keyboardCaptured_)
                machine_.keyEvent(sym, pressed);
        }
    }

    if (emulatorRunning_) {
        ICPU& cpu = machine_.cpu();
        watchpointHit_ = false;
        for (int i = 0; i < cyclesPerFrame_; ++i) {
            machine_.clock();
            cpu.clock();
            drive1541_.clock();
            machine_.cia2().updateIECInputBits();
            ++cycleCount_;

            if (watchpointHit_) {
                emulatorRunning_ = false;
                std::ostringstream msg;
                msg << "[Watchpoint] $" << std::uppercase << std::hex
                    << std::setfill('0') << std::setw(4) << (unsigned)watchpointHitAddr_
                    << (watchpointHitWrite_ ? " WRITE" : " READ");
                termPrint(msg.str());
                termPrint(cpu.stateString());
                watchpointHit_ = false;
                break;
            }

            if (cpu.complete() && !breakpoints_.empty()
                    && breakpoints_.count(cpu.getPC())) {
                emulatorRunning_ = false;
                std::ostringstream bpMsg;
                bpMsg << "[Break] $" << std::uppercase << std::hex
                      << std::setfill('0') << std::setw(4) << (unsigned)cpu.getPC();
                termPrint(bpMsg.str());
                termPrint(cpu.stateString());
                break;
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Top-level render
// ---------------------------------------------------------------------------

void Application::render() {
    if (fullscreen_) {
        drawFullscreenScreen();
        drawModals();
        return;
    }

    drawMenuBar();
    drawToolbar();
    drawStatusBar();
    if (showMachines_) {
        drawMachines();
        if (showPresetDialog_) drawPresetDialog();
        drawModals();
        return;
    }
    if (uiMode_ == UIMode::Desk) {
        drawDesk();
        if (showPresetDialog_) drawPresetDialog();
        drawModals();
        return;
    }
    drawDockSpace();
    if (showScreen_)   drawScreen();
    if (showTerminal_) drawTerminal();
    if (showCpuState_) drawCpuState();
    if (showDisasm_)       drawDisassembler();
    if (showBreakpoints_)  drawBreakpoints();
    if (showWatchpoints_)  drawWatchpoints();
    if (showMemView_)      drawMemoryViewer();
    if (showDesigner_) drawMachineDesigner();
    if (showPresetDialog_) drawPresetDialog();
    drawModals();

    // Per-device panels — uses panelDevices() so fixed chips are found even
    // when they are not direct bus entries (e.g. inside C64IOSpace).
    for (const auto& entry : machine_.panelDevices()) {
        auto it = devicePanelVisible_.find(entry.device);
        if (it == devicePanelVisible_.end() || !it->second) continue;
        bool open = true;
        entry.panel->drawPanel(entry.label.c_str(), &open);
        // Keyboard matrix injected as a collapsible section in the owning device panel.
        if (entry.device == &machine_.cia1())
            injectC64KeyMatrix(entry.label.c_str(), &open);
        else if (entry.device == &machine_.ula())
            injectSpectrumKeyMatrix(entry.label.c_str(), &open);
        if (!open) devicePanelVisible_[entry.device] = false;
    }

    // Peripheral panels
    for (IPeripheral* p : peripherals_) {
        auto* hp = dynamic_cast<IHasPanel*>(p);
        if (!hp) continue;
        bool& vis = peripheralPanelVisible_[p];
        if (!vis) continue;
        hp->drawPanel(p->peripheralName(), &vis);
    }
}

// ---------------------------------------------------------------------------
// Menu bar
// ---------------------------------------------------------------------------

void Application::drawMenuBar() {
    if (!ImGui::BeginMainMenuBar()) return;

    // File ----------------------------------------------------------------
    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("New Machine")) {
            confirm("Start a new machine? The current address map and CPU "
                    "state will be cleared.", [this] { newMachine(); });
        }

        ImGui::Separator();

        if (ImGui::MenuItem("Load ROM...", "Ctrl+O"))
            loadRomDialog();

        ImGui::Separator();

        if (ImGui::MenuItem("Machines...", nullptr, showMachines_))
            showMachines_ = !showMachines_;

        if (ImGui::BeginMenu("Load Preset", !presets_.empty())) {
            for (int pi = 0; pi < (int)presets_.size(); ++pi)
                if (ImGui::MenuItem(presets_[pi].name.c_str()))
                    openPresetSetup(pi);
            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (ImGui::MenuItem("Save Machine Config..."))
            saveMachineConfigDialog();
        if (ImGui::MenuItem("Load Machine Config..."))
            loadMachineConfigDialog();

        ImGui::Separator();

        if (ImGui::MenuItem("Quit", "Alt+F4"))
            running_ = false;

        ImGui::EndMenu();
    }

    // Emulator ------------------------------------------------------------
    if (ImGui::BeginMenu("Emulator")) {
        if (ImGui::MenuItem("Run",   "F5",  emulatorRunning_))  emulatorRun();
        if (ImGui::MenuItem("Pause", "F6", !emulatorRunning_))  emulatorPause();
        ImGui::Separator();
        if (ImGui::MenuItem("Step",  "F10")) emulatorStep();
        ImGui::Separator();
        if (ImGui::MenuItem("Reset", "F8"))  emulatorReset();
        ImGui::Separator();

        if (ImGui::BeginMenu("Speed")) {
            for (int i = 0; i < kSpeedPresetCount; ++i) {
                const auto& p = kSpeedPresets[i];
                if (ImGui::MenuItem(p.label, nullptr, cyclesPerFrame_ == p.cycles))
                    cyclesPerFrame_ = p.cycles;
            }
            ImGui::EndMenu();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Release Keyboard", "Ctrl+Shift+K", false, keyboardCaptured_)) {
            releaseCaptureRequest_ = true;
            machine_.clearKeys();
        }

        ImGui::EndMenu();
    }

    // View ----------------------------------------------------------------
    if (ImGui::BeginMenu("View")) {
        ImGui::MenuItem("Screen",      nullptr, &showScreen_);
        ImGui::MenuItem("Terminal",    nullptr, &showTerminal_);
        ImGui::MenuItem("CPU State",   nullptr, &showCpuState_);
        ImGui::Separator();
        if (ImGui::MenuItem("Fullscreen", "F11 / Ctrl+Shift+F", fullscreen_)) toggleFullscreen();
        ImGui::EndMenu();
    }

    // Machine -------------------------------------------------------------
    if (ImGui::BeginMenu("Machine")) {
        ImGui::MenuItem("Machine Designer", nullptr, &showDesigner_);

        // Device panels — fixed chips + any designer-added devices with panels.
        const auto panels = machine_.panelDevices();
        if (!panels.empty()) ImGui::Separator();
        for (const auto& entry : panels) {
            bool& vis = devicePanelVisible_[entry.device];
            ImGui::MenuItem(entry.label.c_str(), nullptr, &vis);
        }

        ImGui::EndMenu();
    }

    // Debug ---------------------------------------------------------------
    drawPeripheralsMenu();

    if (ImGui::BeginMenu("Debug")) {
        ImGui::MenuItem("Disassembler",    nullptr, &showDisasm_);
        ImGui::MenuItem("Breakpoints",     nullptr, &showBreakpoints_);
        ImGui::MenuItem("Watchpoints",     nullptr, &showWatchpoints_);
        ImGui::MenuItem("Memory Viewer",   nullptr, &showMemView_);
        ImGui::EndMenu();
    }

    // Help ----------------------------------------------------------------
    if (ImGui::BeginMenu("Help")) {
        if (ImGui::MenuItem("About")) {
            termPrint("---");
            termPrint(std::string("The 8-Bit Machine  ") + kAppVersion);
            termPrint("Design your own 8-bit computer.");
            termPrint("Pick a CPU, add devices, wire the address space.");
            termPrint("Author: Christopher W. Olsen <cwolsen@brainchurts.com>");
            termPrint("Copyright (c) 2026 Christopher W. Olsen. All rights reserved.");
            termPrint("---");
        }
        ImGui::EndMenu();
    }

    ImGui::EndMainMenuBar();
}

// ---------------------------------------------------------------------------
// Screen panel
// ---------------------------------------------------------------------------

void Application::updateScreenTexture() {
    auto info = machine_.screenInfo();
    if (info.pixels && info.width > 0 && info.height > 0) {
        // Recreate texture if screen dimensions changed (preset switch)
        if (info.width != screenTexW_ || info.height != screenTexH_) {
            glDeleteTextures(1, &screenTex_);
            glGenTextures(1, &screenTex_);
            glBindTexture(GL_TEXTURE_2D, screenTex_);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA,
                         info.width, info.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            screenTexW_ = info.width;
            screenTexH_ = info.height;
        }

        // VIC has a dirty flag; ULA and others always upload every frame
        VIC6566& vic = machine_.vic();
        bool vicActive = (info.pixels == vic.framebuffer());
        if (!vicActive || vic.frameDirty()) {
            glBindTexture(GL_TEXTURE_2D, screenTex_);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0,
                            info.width, info.height,
                            GL_RGBA, GL_UNSIGNED_BYTE, info.pixels);
            glBindTexture(GL_TEXTURE_2D, 0);
            if (vicActive) vic.clearDirty();
        }
    }
}

void Application::drawScreen() {
    auto info = machine_.screenInfo();

    // Enforce a minimum window size of 1× native resolution so the image
    // always fits without a scrollbar.
    {
        const float titleH = ImGui::GetFrameHeight() + ImGui::GetStyle().WindowPadding.y * 2.0f;
        const float minW   = info.width  > 0 ? float(info.width)  : 320.0f;
        const float minH   = info.height > 0 ? float(info.height) : 200.0f;
        ImGui::SetNextWindowSizeConstraints({ minW, minH + titleH }, { FLT_MAX, FLT_MAX });
    }

    ImGui::Begin("Screen", &showScreen_,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    updateScreenTexture();

    // Keyboard capture follows window focus. Ctrl+Shift+K drops focus.
    if (releaseCaptureRequest_) {
        ImGui::SetWindowFocus(nullptr);
        releaseCaptureRequest_ = false;
    }
    const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
    if (keyboardCaptured_ && !focused) machine_.clearKeys();
    keyboardCaptured_ = focused;

    ImVec2 avail = ImGui::GetContentRegionAvail();
    float  w     = info.width  > 0 ? float(info.width)  : 1.0f;
    float  h     = info.height > 0 ? float(info.height) : 1.0f;
    float  scale = std::min(avail.x / w, avail.y / h);
    const ImVec2 sz{ w * scale, h * scale };

    ImGui::Image(static_cast<ImTextureID>(screenTex_), sz);

    if (keyboardCaptured_) {
        const ImVec2 p0 = ImGui::GetItemRectMin();
        const ImVec2 p1 = ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddRect(p0, p1, ui::u32(ui::theme().accent), 0.0f, 0, 2.0f);
    }

    ImGui::End();
}

// ---------------------------------------------------------------------------
// Terminal panel
// ---------------------------------------------------------------------------

void Application::drawTerminal() {
    ImGui::Begin("Terminal", &showTerminal_);

    const float footerH = ImGui::GetStyle().ItemSpacing.y
                        + ImGui::GetFrameHeightWithSpacing();

    ImGui::BeginChild("##output", { 0.0f, -footerH }, false,
                      ImGuiWindowFlags_HorizontalScrollbar);

    ImGui::PushStyleColor(ImGuiCol_Text, ui::theme().ok);
    ui::PushMono();
    for (const auto& line : termLines_)
        ImGui::TextUnformatted(line.c_str());
    ImGui::PopFont();
    ImGui::PopStyleColor();

    if (termScrollToBottom_) {
        ImGui::SetScrollHereY(1.0f);
        termScrollToBottom_ = false;
    }
    ImGui::EndChild();

    ImGui::Separator();
    ImGui::SetNextItemWidth(-1.0f);
    const bool enter = ImGui::InputText(
        "##cmd", termInput_, sizeof(termInput_),
        ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SetItemDefaultFocus();

    if (enter && termInput_[0] != '\0') {
        termPrint(std::string("> ") + termInput_);
        std::memset(termInput_, 0, sizeof(termInput_));
        ImGui::SetKeyboardFocusHere(-1);
    }

    ImGui::End();
}

// ---------------------------------------------------------------------------
// CPU State panel
// ---------------------------------------------------------------------------

void Application::drawCpuState() {
    ImGui::SetNextWindowSizeConstraints({ 200.0f, 180.0f }, { 400.0f, 500.0f });
    ImGui::Begin("CPU State", &showCpuState_);

    ICPU& cpu = machine_.cpu();
    const uint8_t p = cpu.regP();

    ImGui::TextUnformatted(cpu.cpuName());
    ImGui::Separator();
    ui::PushMono();

    ImGui::Text("PC   $%04X", (unsigned)cpu.getPC());
    ImGui::Text("A    $%02X    (%3d)", (unsigned)cpu.regA(), (unsigned)cpu.regA());
    ImGui::Text("X    $%02X    (%3d)", (unsigned)cpu.regX(), (unsigned)cpu.regX());
    ImGui::Text("Y    $%02X    (%3d)", (unsigned)cpu.regY(), (unsigned)cpu.regY());
    ImGui::Text("SP   $%02X", (unsigned)cpu.regSP());
    ImGui::Text("P    $%02X", (unsigned)p);
    ImGui::Separator();

    auto flagCell = [&](const char* name, bool set) { ui::FlagBit(name, set); };

    ImGui::TextUnformatted("Flags  ");
    ImGui::SameLine(0.0f, 0.0f);
    flagCell("N", p & 0x80);
    flagCell("V", p & 0x40);
    flagCell("-", p & 0x20);
    flagCell("B", p & 0x10);
    flagCell("D", p & 0x08);
    flagCell("I", p & 0x04);
    flagCell("Z", p & 0x02);
    flagCell("C", p & 0x01);

    ImGui::Separator();
    ImGui::Text("Cycles  %llu", (unsigned long long)cycleCount_);
    ImGui::PopFont();

    ImGui::End();
}


// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------


void Application::termPrint(const std::string& line) {
    termLines_.push_back(line);
    // Cap scrollback so a long session can't grow the buffer without bound.
    static constexpr size_t kMaxTermLines = 5000;
    if (termLines_.size() > kMaxTermLines)
        termLines_.erase(termLines_.begin(),
                         termLines_.begin() + (termLines_.size() - kMaxTermLines));
    termScrollToBottom_ = true;
}

// ---------------------------------------------------------------------------
// Modal dialogs
// ---------------------------------------------------------------------------

void Application::showError(const std::string& msg) {
    errorPopupMsg_ = msg;
}

void Application::confirm(const std::string& msg, std::function<void()> onYes) {
    confirmMsg_    = msg;
    confirmAction_ = std::move(onYes);
}

void Application::drawModals() {
    // Error modal --------------------------------------------------------
    if (!errorPopupMsg_.empty() && !ImGui::IsPopupOpen("Error##modal"))
        ImGui::OpenPopup("Error##modal");
    if (ImGui::BeginPopupModal("Error##modal", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("%s", errorPopupMsg_.c_str());
        ImGui::Separator();
        if (ImGui::Button("OK", ImVec2(120, 0))) {
            errorPopupMsg_.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // Confirm modal ------------------------------------------------------
    if (!confirmMsg_.empty() && !ImGui::IsPopupOpen("Confirm##modal"))
        ImGui::OpenPopup("Confirm##modal");
    if (ImGui::BeginPopupModal("Confirm##modal", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("%s", confirmMsg_.c_str());
        ImGui::Separator();
        if (ImGui::Button("Yes", ImVec2(120, 0))) {
            auto action = confirmAction_;
            confirmMsg_.clear();
            confirmAction_ = nullptr;
            ImGui::CloseCurrentPopup();
            if (action) action();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0))) {
            confirmMsg_.clear();
            confirmAction_ = nullptr;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void Application::emulatorStep() {
    emulatorRunning_ = false;
    ICPU& cpu = machine_.cpu();
    do {
        machine_.clock();
        cpu.clock();
        drive1541_.clock();
        machine_.cia2().updateIECInputBits();
        ++cycleCount_;
    } while (!cpu.complete());
    termPrint(cpu.stateString());
}

void Application::emulatorReset() {
    machine_.reset();
    drive1541_.reset();
    cycleCount_      = 0;
    emulatorRunning_ = false;

    termLines_.clear();
    termPrint(std::string("The 8-Bit Machine  ") + kAppVersion + "  |  Machine Designer");
    termPrint("=============================================");
    termPrint("Design your own 8-bit computer.");
    termPrint("Pick a CPU, add devices, wire the address space.");
    termPrint("");
    termPrint("Default machine: MOS 8502 + CIA1 + CIA2 + 64 KB RAM");
    termPrint("System reset.");
    termPrint(machine_.cpu().stateString());
    termPrint("");
    termPrint("Keyboard shortcuts:");
    termPrint("  F5   Run       F6  Pause");
    termPrint("  F8   Reset     F10 Step");
    termPrint("");
}

// ---------------------------------------------------------------------------
// ROM loading
// ---------------------------------------------------------------------------

void Application::loadRomDialog() {
    const std::string path = FileDialog::openFile(
        "Load ROM", {"prg", "PRG", "bin", "BIN", "rom", "ROM"});

    if (path.empty()) return;

    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        termPrint("[ROM] Error: cannot open file.");
        showError("Could not open ROM file:\n" + path);
        return;
    }

    const auto fileSize = static_cast<size_t>(file.tellg());
    file.seekg(0, std::ios::beg);

    if (fileSize == 0) {
        termPrint("[ROM] Error: file is empty.");
        showError("ROM file is empty:\n" + path);
        return;
    }

    auto toLower = [](std::string s) {
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    const size_t dot      = path.rfind('.');
    const std::string ext = dot != std::string::npos ? toLower(path.substr(dot + 1)) : "";
    const bool isPrg      = (ext == "prg");

    uint16_t loadAddr  = 0x0200;
    size_t   dataBytes = fileSize;

    if (isPrg) {
        if (fileSize < 3) {
            termPrint("[ROM] Error: PRG file too small (need at least 3 bytes).");
            showError("PRG file too small — needs at least 3 bytes "
                      "(2-byte load address + data).");
            return;
        }
        const uint8_t lo = static_cast<uint8_t>(file.get());
        const uint8_t hi = static_cast<uint8_t>(file.get());
        loadAddr  = static_cast<uint16_t>((hi << 8) | lo);
        dataBytes = fileSize - 2;
    }

    Bus& bus = machine_.bus();
    uint16_t addr       = loadAddr;
    size_t   bytesLoaded = 0;

    for (size_t i = 0; i < dataBytes; ++i) {
        const int c = file.get();
        if (c == EOF) break;
        bus.write(addr++, static_cast<uint8_t>(c));
        ++bytesLoaded;
    }

    bus.write(0xFFFC, loadAddr & 0x00FF);
    bus.write(0xFFFD, (loadAddr >> 8) & 0x00FF);

    machine_.cpu().reset();
    cycleCount_      = 0;
    emulatorRunning_ = false;
    disasmViewAddr_  = loadAddr;
    disasmFollowPC_  = true;
    showDisasm_      = true;

    const size_t slash     = path.find_last_of("/\\");
    const std::string filename = slash != std::string::npos ? path.substr(slash + 1) : path;

    std::ostringstream ss;
    ss << std::uppercase << std::hex << std::setfill('0');

    termPrint("---");
    termPrint("[ROM] " + filename);
    ss << "[ROM] Format: " << (isPrg ? "PRG (Commodore)" : "raw binary");
    termPrint(ss.str());  ss.str("");

    ss << "[ROM] Load address : $" << std::setw(4) << loadAddr;
    termPrint(ss.str());  ss.str("");

    ss << "[ROM] Bytes loaded : " << std::dec << bytesLoaded;
    termPrint(ss.str());  ss.str("");

    ss << "[ROM] End address  : $" << std::uppercase << std::hex
       << std::setw(4) << static_cast<uint16_t>(loadAddr + bytesLoaded - 1);
    termPrint(ss.str());

    termPrint("System reset — PC → $" + [&]{
        std::ostringstream t;
        t << std::uppercase << std::hex << std::setfill('0') << std::setw(4) << loadAddr;
        return t.str();
    }());
    termPrint(machine_.cpu().stateString());
    termPrint("---");
}

// ---------------------------------------------------------------------------
// Session persistence
// ---------------------------------------------------------------------------

std::string Application::sessionFilePath() const {
    char* prefPath = SDL_GetPrefPath("the8bitmachine", "The8BitMachine");
    if (!prefPath) return "";
    std::string path = std::string(prefPath) + "last_session.json";
    SDL_free(prefPath);
    return path;
}

void Application::saveUIState(const std::string& path) {
    using json = nlohmann::json;

    json root;
    {
        std::ifstream f(path);
        if (f) { try { root = json::parse(f); } catch (...) {} }
    }

    json ui;
    ui["show_screen"]      = showScreen_;
    ui["show_terminal"]    = showTerminal_;
    ui["show_cpu_state"]   = showCpuState_;
    ui["show_disasm"]      = showDisasm_;
    ui["show_mem_view"]    = showMemView_;
    ui["show_breakpoints"] = showBreakpoints_;
    ui["show_watchpoints"] = showWatchpoints_;
    ui["show_designer"]    = showDesigner_;
    ui["disasm_follow_pc"] = disasmFollowPC_;
    ui["mem_follow_pc"]    = memViewFollowPC_;
    ui["allow_rom_edit"]   = allowRomEdit_;

    json devPanels = json::object();
    for (const auto& e : machine_.bus().devices()) {
        auto it = devicePanelVisible_.find(e.device);
        if (it != devicePanelVisible_.end())
            devPanels[e.label] = it->second;
    }
    ui["device_panels"] = devPanels;

    json periphPanels = json::object();
    json periphImages = json::object();
    for (auto* p : peripherals_) {
        const std::string name = p->peripheralName();
        auto it = peripheralPanelVisible_.find(p);
        if (it != peripheralPanelVisible_.end())
            periphPanels[name] = it->second;
        if (!p->mountedImage().empty())
            periphImages[name] = p->mountedImage();
    }
    ui["peripheral_panels"]  = periphPanels;
    ui["peripheral_images"]  = periphImages;
    ui["drive1541_warp"]     = drive1541_.warpEnabled();

    json presetRoms = json::object();
    for (const auto& [type, roms] : romPathsByPreset_) {
        json m = json::object();
        for (const auto& [key, path] : roms)
            if (!path.empty()) m[key] = path;
        if (!m.empty()) presetRoms[type] = m;
    }
    ui["preset_roms"]    = presetRoms;
    ui["ui_mode"]        = (uiMode_ == UIMode::Desk) ? "desk" : "panels";
    ui["desk_scale"]     = deskScale_;
    ui["recent_configs"] = recentConfigs_;

    json bpArray = json::array();
    for (uint16_t addr : breakpoints_)
        bpArray.push_back(addr);
    ui["breakpoints"] = bpArray;

    json wpArray = json::array();
    for (const auto& wp : watchpoints_) {
        json w;
        w["addr"]     = wp.addr;
        w["on_read"]  = wp.onRead;
        w["on_write"] = wp.onWrite;
        wpArray.push_back(w);
    }
    ui["watchpoints"] = wpArray;

    root["ui"] = ui;
    std::ofstream f(path);
    if (f) f << root.dump(2);
}

void Application::loadUIState(const std::string& path) {
    using json = nlohmann::json;

    json root;
    {
        std::ifstream f(path);
        if (!f) return;
        try { root = json::parse(f); } catch (...) { return; }
    }
    if (!root.contains("ui")) return;
    const json& ui = root["ui"];

    showScreen_      = ui.value("show_screen",      showScreen_);
    showTerminal_    = ui.value("show_terminal",     showTerminal_);
    showCpuState_    = ui.value("show_cpu_state",    showCpuState_);
    showDisasm_      = ui.value("show_disasm",       showDisasm_);
    showMemView_     = ui.value("show_mem_view",     showMemView_);
    showBreakpoints_ = ui.value("show_breakpoints",  showBreakpoints_);
    showWatchpoints_ = ui.value("show_watchpoints",  showWatchpoints_);
    showDesigner_    = ui.value("show_designer",     showDesigner_);
    disasmFollowPC_  = ui.value("disasm_follow_pc",  disasmFollowPC_);
    memViewFollowPC_ = ui.value("mem_follow_pc",     memViewFollowPC_);
    allowRomEdit_    = ui.value("allow_rom_edit",    allowRomEdit_);

    uiMode_    = (ui.value("ui_mode", "desk") == "desk") ? UIMode::Desk : UIMode::Panels;
    deskScale_ = ui.value("desk_scale", deskScale_);

    if (ui.contains("preset_roms") && ui["preset_roms"].is_object()) {
        for (const auto& [type, roms] : ui["preset_roms"].items())
            if (roms.is_object())
                for (const auto& [key, path] : roms.items())
                    if (path.is_string())
                        romPathsByPreset_[type][key] = path.get<std::string>();
    }
    if (ui.contains("recent_configs") && ui["recent_configs"].is_array()) {
        recentConfigs_.clear();
        for (const auto& v : ui["recent_configs"])
            if (v.is_string()) recentConfigs_.push_back(v.get<std::string>());
    }

    if (ui.contains("device_panels") && ui["device_panels"].is_object()) {
        for (const auto& e : machine_.bus().devices()) {
            const auto& dp = ui["device_panels"];
            if (dp.contains(e.label))
                devicePanelVisible_[e.device] = dp[e.label].get<bool>();
        }
    }

    if (ui.contains("peripheral_panels") && ui["peripheral_panels"].is_object()) {
        const auto& pp = ui["peripheral_panels"];
        for (auto* p : peripherals_) {
            if (pp.contains(p->peripheralName()))
                peripheralPanelVisible_[p] = pp[p->peripheralName()].get<bool>();
        }
    }

    if (ui.contains("peripheral_images") && ui["peripheral_images"].is_object()) {
        const auto& pi = ui["peripheral_images"];
        std::string restoreErrors;
        for (auto* p : peripherals_) {
            if (!pi.contains(p->peripheralName())) continue;
            const auto img = pi[p->peripheralName()].get<std::string>();
            if (!p->mount(img)) {
                termPrint(std::string("[Restore] Could not remount ") +
                          p->peripheralName() + ": " + p->mountError());
                restoreErrors += std::string(p->peripheralName()) + ": " +
                                 p->mountError() + "\n";
            }
        }
        if (!restoreErrors.empty())
            showError("Some saved media could not be remounted:\n\n" + restoreErrors);
    }

    if (ui.value("drive1541_warp", false))
        drive1541_.setWarpEnabled(true);

    if (ui.contains("breakpoints") && ui["breakpoints"].is_array()) {
        for (const auto& bp : ui["breakpoints"])
            breakpoints_.insert(bp.get<uint16_t>());
    }

    if (ui.contains("watchpoints") && ui["watchpoints"].is_array()) {
        for (const auto& wp : ui["watchpoints"]) {
            Watchpoint w;
            w.addr    = wp.value("addr",     uint16_t(0));
            w.onRead  = wp.value("on_read",  true);
            w.onWrite = wp.value("on_write", true);
            watchpoints_.push_back(w);
        }
    }
}

// ---------------------------------------------------------------------------
// Machine config dialogs
// ---------------------------------------------------------------------------

void Application::saveMachineConfigDialog() {
    const std::string path = FileDialog::saveFile(
        "Save Machine Config", "machine.json", {"json"});
    if (path.empty()) return;

    const auto result = machine_.saveConfig(path, cyclesPerFrame_);
    termPrint(result.message);
    if (result.ok) pushRecentConfig(path);
}

void Application::loadMachineConfigDialog() {
    const std::string path = FileDialog::openFile(
        "Load Machine Config", {"json"});
    if (path.empty()) return;
    loadMachineConfig(path);
}

void Application::loadMachineConfig(const std::string& path) {
    const auto result = machine_.loadConfig(path);
    termPrint(result.message);
    if (!result.ok) { showError(result.message); return; }

    if (result.hasPreset) {
        // Preset configs rebuild the machine internally — no extra reset needed.
        keyMatrixTranspose_ = result.keyMatrixTranspose;
        screenTexW_ = screenTexH_ = 0;
        rewirePeripherals(result.presetType);
    } else {
        machine_.reset();
        rewirePeripherals("");
    }
    if (result.cyclesPerFrame > 0)
        cyclesPerFrame_ = result.cyclesPerFrame;
    cycleCount_      = 0;
    emulatorRunning_ = false;
    memColorsDirty_  = true;
    termPrint(machine_.cpu().stateString());
    pushRecentConfig(path);
    showMachines_ = false;
}

void Application::newMachine() {
    emulatorRunning_ = false;
    machine_.resetAddressMap();
    machine_.reset();
    screenTexW_ = 0; screenTexH_ = 0;
    disasmLabels_.clear();
    disasmLabels_[Bus::CHAR_OUT_ADDR] = "CHAR_OUT";
    disasmViewAddr_  = 0x0000;
    allowRomEdit_    = false;
    memColorsDirty_  = true;
    cycleCount_      = 0;
    rewirePeripherals("");   // clears peripherals, name, sets custom accent
    showMachines_    = false;
}

void Application::pushRecentConfig(const std::string& path) {
    recentConfigs_.erase(
        std::remove(recentConfigs_.begin(), recentConfigs_.end(), path),
        recentConfigs_.end());
    recentConfigs_.insert(recentConfigs_.begin(), path);
    if (recentConfigs_.size() > 6) recentConfigs_.resize(6);
}

// ---------------------------------------------------------------------------
// Peripherals menu
// ---------------------------------------------------------------------------

// C64 KERNAL zero-page locations used by the warp-load trap.
namespace C64ZP {
    constexpr uint16_t FN_LEN    = 0x00B7;  // current filename length
    constexpr uint16_t FN_PTR_LO = 0x00BB;  // filename pointer (lo/hi)
    constexpr uint16_t FN_PTR_HI = 0x00BC;
    constexpr uint16_t STATUS    = 0x0090;  // I/O status byte ($04 = file not found)
    constexpr uint16_t LOAD_LO   = 0x00AC;  // load start address (lo/hi)
    constexpr uint16_t LOAD_HI   = 0x00AD;
    constexpr uint16_t END_LO    = 0x00AE;  // load end address (lo/hi)
    constexpr uint16_t END_HI    = 0x00AF;
}

// KERNAL ILOAD trap: read the requested filename from zero page, serve it from
// the mounted image straight into RAM, and set the status bytes the KERNAL
// expects so the caller sees a clean successful load.
void Application::performWarpLoad() {
    Memory& ram = machine_.ram();
    uint8_t  fnLen = ram.read(C64ZP::FN_LEN);
    uint16_t fnPtr = ram.read(C64ZP::FN_PTR_LO) |
                     (uint16_t(ram.read(C64ZP::FN_PTR_HI)) << 8);

    // Convert PETSCII filename to ASCII (same mapping as D64/T64).
    std::string name;
    for (int i = 0; i < fnLen; ++i) {
        uint8_t c = ram.read(fnPtr + i);
        if (c >= 0x41 && c <= 0x5A) c = c - 0x41 + 'a';
        else if (c >= 0x61 && c <= 0x7A) c = c - 0x61 + 'A';
        name += static_cast<char>(c);
    }

    auto data = drive1541_.loadFile(name);
    if (data.size() < 3) {
        ram.write(C64ZP::STATUS, 0x04);   // file not found
        return;
    }

    uint16_t loadAddr = data[0] | (uint16_t(data[1]) << 8);
    for (size_t i = 2; i < data.size(); ++i)
        ram.write(loadAddr + static_cast<uint16_t>(i - 2), data[i]);
    uint16_t endAddr = loadAddr + static_cast<uint16_t>(data.size() - 2);

    ram.write(C64ZP::STATUS, 0x00);
    ram.write(C64ZP::LOAD_LO, loadAddr & 0xFF);
    ram.write(C64ZP::LOAD_HI, loadAddr >> 8);
    ram.write(C64ZP::END_LO,  endAddr & 0xFF);
    ram.write(C64ZP::END_HI,  endAddr >> 8);

    char buf[5];
    std::snprintf(buf, sizeof buf, "%04X", loadAddr);
    termPrint(std::string("[Warp] Loaded \"") + name + "\" at $" + buf);
}

// Mount media on any peripheral and (for the 1541) arm the warp-load trap.
void Application::mountDriveImage(IPeripheral* p, const std::string& path) {
    if (!p->mount(path)) {
        termPrint(std::string("[") + p->mediaKind() + "] Mount failed: " + p->mountError());
        showError(std::string("Failed to mount on ") + p->peripheralName() + ":\n" + p->mountError());
        return;
    }
    termPrint(std::string("[") + p->mediaKind() + "] Mounted: " + path);
    if (dynamic_cast<Drive1541*>(p)) {
        machine_.warpLoadTrap().onActivate_ = [this]() { performWarpLoad(); };
        if (drive1541_.warpEnabled()) machine_.enableWarpLoad();
    }
}

void Application::ejectMedia(IPeripheral* p) {
    p->eject();
    termPrint(std::string("[") + p->mediaKind() + "] Ejected " + p->peripheralName());
    if (dynamic_cast<Drive1541*>(p)) {
        machine_.disableWarpLoad();
        machine_.warpLoadTrap().onActivate_ = nullptr;
    }
}

void Application::browseMedia(IPeripheral* p) {
    std::vector<std::string> filters;
    for (const auto& e : p->mediaExtensions()) {
        filters.push_back(e);
        std::string up = e;
        for (auto& c : up) c = (char)std::toupper((unsigned char)c);
        filters.push_back(up);
    }
    const std::string path = FileDialog::openFile(
        (std::string("Mount on ") + p->peripheralName()).c_str(), filters);
    if (!path.empty()) mountDriveImage(p, path);
}

// A file dropped onto the window goes to the first peripheral that accepts
// its extension.
void Application::handleDroppedFile(const std::string& path) {
    std::string ext;
    const size_t dot = path.rfind('.');
    if (dot != std::string::npos) ext = path.substr(dot + 1);
    for (auto& c : ext) c = (char)std::tolower((unsigned char)c);

    for (IPeripheral* p : peripherals_) {
        for (const auto& e : p->mediaExtensions()) {
            if (e == ext) { mountDriveImage(p, path); return; }
        }
    }
    showError("Nothing on this machine takes ." + ext + " files.");
}

void Application::drawPeripheralEntry(IPeripheral* p) {
    ImGui::PushID(p);

    // Panel toggle (if the peripheral has one)
    if (dynamic_cast<IHasPanel*>(p)) {
        bool& vis = peripheralPanelVisible_[p];
        ImGui::MenuItem(p->peripheralName(), nullptr, &vis);
    } else {
        ImGui::TextDisabled("%s", p->peripheralName());
    }

    // Mount / Eject sub-menu
    if (ImGui::BeginMenu("  Image")) {
        if (!p->mountedImage().empty()) {
            ImGui::TextDisabled("%s", p->mountedImage().c_str());
            if (ImGui::MenuItem("Eject")) ejectMedia(p);
        } else {
            ImGui::TextDisabled("(no image)");
        }
        std::string label = "Mount";
        for (const auto& e : p->mediaExtensions()) label += " ." + e;
        label += "...";
        if (ImGui::MenuItem(label.c_str())) browseMedia(p);
        ImGui::EndMenu();
    }

    if (!p->mountError().empty()) {
        ImGui::SameLine();
        ui::TextErr("!");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", p->mountError().c_str());
    }

    ImGui::PopID();
}

void Application::drawPeripheralsMenu() {
    if (peripherals_.empty()) return;
    if (!ImGui::BeginMenu("Peripherals")) return;

    for (IPeripheral* p : peripherals_)
        drawPeripheralEntry(p);

    ImGui::EndMenu();
}
