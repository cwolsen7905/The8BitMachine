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

#include <algorithm>
#include <cctype>
#include <iterator>
#include <cstdio>
#include <cstring>

static constexpr const char* kAppVersion = T8BM_VERSION;   // from CMake

// ---------------------------------------------------------------------------
// Construction / destruction
// ---------------------------------------------------------------------------

Application::Application() {
    std::memset(termInput_, 0, sizeof(termInput_));

    memEditor_.UserData = this;

    memEditor_.ReadFn = [](const ImU8* /*mem*/, size_t off, void* ud) -> ImU8 {
        return static_cast<Application*>(ud)->machine_.bus().peek(static_cast<uint16_t>(off));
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
    if (controller_)  SDL_GameControllerClose(controller_);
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
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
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

    // --- SDL audio: mono float32 at 44100 Hz, 512-sample callback ---
    SDL_AudioSpec want{};
    want.freq     = 44100;
    want.format   = AUDIO_F32SYS;
    want.channels = 1;
    want.samples  = 512;
    want.callback = [](void* ud, Uint8* stream, int len) {
        auto* m = static_cast<Machine*>(ud);
        auto* out = reinterpret_cast<float*>(stream);
        const int frames = len / int(sizeof(float));
        m->sid().generateSamples(out, frames, AudioSink::kSampleRate);
        m->audio().mixInto(out, frames);      // speaker, beeper, VIC-20 voices
    };
    want.userdata = &machine_;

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
                    rewirePeripherals("");
                }
                applySavedSpeed(result);
                cycleCount_ = 0;
            }
            try { loadUIState(sessionPath); }
            catch (const std::exception& e) {      // a damaged file must not stop the app
                termPrint(std::string("[Session] Some settings were not restored: ") + e.what());
            }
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
        {
            machine_.clearKeys();
            joyKeys_ = 0;
        }

        if (e.type == SDL_CONTROLLERDEVICEADDED && !controller_) {
            controller_ = SDL_GameControllerOpen(e.cdevice.which);
            if (controller_) {
                termPrint(std::string("[Joystick] ") + SDL_GameControllerName(controller_) + " connected");
                if (joyPort_ == 0 && machine_.joystickPorts() > 0) joyPort_ = machine_.joystickPorts();
            }
        }
        if (e.type == SDL_CONTROLLERDEVICEREMOVED && controller_ &&
            e.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller_))) {
            SDL_GameControllerClose(controller_);
            controller_ = nullptr;
        }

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
            if (keyboardCaptured_) {
                if (joyPort_ != 0) {
                    uint8_t bit = 0;
                    switch (sym) {
                        case SDLK_UP:    bit = 0x01; break;
                        case SDLK_DOWN:  bit = 0x02; break;
                        case SDLK_LEFT:  bit = 0x04; break;
                        case SDLK_RIGHT: bit = 0x08; break;
                        case SDLK_LALT: case SDLK_RALT: bit = 0x10; break;
                        default: break;
                    }
                    if (bit) {
                        if (pressed) joyKeys_ |= bit; else joyKeys_ &= uint8_t(~bit);
                        continue;
                    }
                }
                machine_.keyEvent(sym, pressed);
            }
        }
    }

    sendJoystick();
    runForElapsedTime();
    if (!pendingProgram_.empty() && double(cycleCount_) >= machine_.clockHz() * 3.5)
        runProgram(std::string(pendingProgram_));
}

bool Application::stepMachine() {
    const bool ran = machine_.tick();
    if (ran && activePresetType_ == "c64") {
        // The drive answers bit for bit, so it moves with the CPU.
        drive1541_.clock();
        machine_.cia2().updateIECInputBits();
    }
    ++cycleCount_;
    return ran;
}

// Run the machine for as long as really passed since the last call, so its
// speed doesn't depend on the display's refresh rate.
void Application::runForElapsedTime() {
    const Uint64 now = SDL_GetPerformanceCounter();
    const double freq = double(SDL_GetPerformanceFrequency());
    // After a stall (a file dialog, a sleeping laptop) carry on, don't catch up.
    const double elapsed = std::min(double(now - lastTick_) / freq, 0.05);
    lastTick_ = now;
    if (!emulatorRunning_) { cycleDebt_ = 0.0; return; }

    cycleDebt_ += elapsed * 60.0 * cyclesPerFrame_;
    int cycles = int(cycleDebt_);
    cycleDebt_ -= cycles;

    ICPU& cpu = machine_.cpu();
    watchpointHit_ = false;
    auto stop = [&](const char* what, uint16_t addr, const char* suffix) {
        emulatorRunning_ = false;
        termPrint(std::string(what) + ui::hex16(addr) + suffix);
        termPrint(cpu.stateString());
    };
    for (int i = 0; i < cycles; ++i) {
        const bool ran = stepMachine();
        if (watchpointHit_) {
            watchpointHit_ = false;
            stop("[Watchpoint] ", watchpointHitAddr_, watchpointHitWrite_ ? " WRITE" : " READ");
            return;
        }
        if (ran && !breakpoints_.empty() && cpu.complete() && breakpoints_.count(cpu.getPC())) {
            stop("[Break] ", cpu.getPC(), "");
            return;
        }
        // A host too slow for this speed drops time instead of locking up.
        if ((i & 0x3FFF) == 0x3FFF &&
            double(SDL_GetPerformanceCounter() - now) / freq > 0.05) { cycleDebt_ = 0.0; return; }
    }
}

void Application::sendJoystick() {
    uint8_t bits = joyKeys_;
    if (controller_) {
        auto btn  = [&](SDL_GameControllerButton b) { return SDL_GameControllerGetButton(controller_, b) != 0; };
        const int x = SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_LEFTX);
        const int y = SDL_GameControllerGetAxis(controller_, SDL_CONTROLLER_AXIS_LEFTY);
        if (btn(SDL_CONTROLLER_BUTTON_DPAD_UP)    || y < -12000) bits |= 0x01;
        if (btn(SDL_CONTROLLER_BUTTON_DPAD_DOWN)  || y >  12000) bits |= 0x02;
        if (btn(SDL_CONTROLLER_BUTTON_DPAD_LEFT)  || x < -12000) bits |= 0x04;
        if (btn(SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || x >  12000) bits |= 0x08;
        if (btn(SDL_CONTROLLER_BUTTON_A) || btn(SDL_CONTROLLER_BUTTON_B)) bits |= 0x10;
    }
    if (joyPort_ == 0) bits = 0;
    if (bits == joySent_) return;
    joySent_ = bits;
    machine_.setJoystick(joyPort_ == 0 ? 1 : joyPort_, bits);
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
    drawCommandCenter();
    if (showPresetDialog_) drawPresetDialog();
    drawModals();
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

        const bool commodore = activePresetType_ == "c64" || activePresetType_ == "vic20"
                            || activePresetType_ == "pet";
        if (ImGui::MenuItem("Run Program (.prg)...", nullptr, false, commodore)) {
            const std::string path = FileDialog::openFile("Run Program", { "prg", "PRG" });
            if (!path.empty()) runProgram(path);
        }
        if (ImGui::MenuItem("Load ROM into Memory..."))
            loadRomDialog();

        ImGui::Separator();

        if (ImGui::MenuItem("Machines...", nullptr, showMachines_))
            showMachines_ = !showMachines_;
        if (ImGui::MenuItem("Find ROMs in a Folder..."))
            findRoms();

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
                if (ImGui::MenuItem(p.label, nullptr, cyclesPerFrame_ == cyclesFor(p)))
                    cyclesPerFrame_ = cyclesFor(p);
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
        if (ImGui::MenuItem("Machines", nullptr, showMachines_)) showMachines_ = !showMachines_;
        if (ImGui::MenuItem("Desk", nullptr, uiMode_ == UIMode::Desk && !showMachines_)) {
            uiMode_ = UIMode::Desk; showMachines_ = false;
        }
        if (ImGui::MenuItem("Command Center", nullptr, uiMode_ == UIMode::CommandCenter && !showMachines_)) {
            uiMode_ = UIMode::CommandCenter; showMachines_ = false;
        }
        ImGui::Separator();
        if (ImGui::BeginMenu("Monitor Scale")) {
            const char* labels[] = { "Fit", "1x", "2x", "3x", "4x" };
            for (int i = 0; i < 5; ++i)
                if (ImGui::MenuItem(labels[i], nullptr, deskScale_ == i)) deskScale_ = i;
            ImGui::EndMenu();
        }
        ImGui::MenuItem("Scanlines", nullptr, &scanlines_);
        if (ImGui::MenuItem("Fullscreen", "F11 / Ctrl+Shift+F", fullscreen_)) toggleFullscreen();
        ImGui::Separator();
        if (ImGui::MenuItem("Reset Layout")) {
            ccSplitX_ = 0.74f; ccSplitY_ = 0.64f;
            ccDebugTab_ = 0;   ccChipTab_ = 0;   ccMachineTab_ = 0;
            deskScale_  = 0;
        }
        ImGui::EndMenu();
    }

    drawPeripheralsMenu();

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
        glBindTexture(GL_TEXTURE_2D, screenTex_);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, info.width, info.height,
                        GL_RGBA, GL_UNSIGNED_BYTE, info.pixels);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
}

ImVec2 Application::screenSize() const {
    const auto info = machine_.screenInfo();
    if (info.width <= 0 || info.height <= 0) return { 320.0f, 200.0f };
    return { float(info.width) * info.aspect, float(info.height) };
}

// Darken the lower edge of every picture line, like the gaps between a CRT's
// scan lines. Pointless when lines are under two pixels tall.
void Application::drawScanlines(ImVec2 o, ImVec2 size) {
    const int lines = machine_.screenInfo().height;
    if (!scanlines_ || lines <= 0 || size.y / float(lines) < 2.0f) return;
    const float h = size.y / float(lines);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (int i = 0; i < lines; ++i)
        dl->AddRectFilled({ o.x, o.y + (float(i) + 0.68f) * h }, { o.x + size.x, o.y + float(i + 1) * h },
                          IM_COL32(0, 0, 0, 85));
}

// Capture rule shared by the Desk glass and the Command Center screen pane:
// clicking the screen image captures, clicking anywhere else releases, and
// Ctrl+Shift+K releases explicitly. Call right after drawing the image.
void Application::updateKeyboardCaptureFromImage() {
    if (releaseCaptureRequest_) {
        releaseCaptureRequest_ = false;
        if (keyboardCaptured_) { keyboardCaptured_ = false; machine_.clearKeys(); }
        return;
    }
    if (ImGui::IsItemClicked()) {
        keyboardCaptured_ = true;
    } else if (keyboardCaptured_ && ImGui::IsMouseClicked(ImGuiMouseButton_Left)
               && !ImGui::IsItemHovered()) {
        keyboardCaptured_ = false;
        machine_.clearKeys();
    }
}

void Application::drawScreenContent() {
    updateScreenTexture();

    ImVec2 avail = ImGui::GetContentRegionAvail();
    const float w = screenSize().x, h = screenSize().y;
    float  scale = std::min(avail.x / w, avail.y / h);
    const ImVec2 sz{ w * scale, h * scale };

    // Centre the image in the pane.
    const ImVec2 c = ImGui::GetCursorPos();
    ImGui::SetCursorPos({ c.x + (avail.x - sz.x) * 0.5f, c.y + (avail.y - sz.y) * 0.5f });
    ImGui::Image(static_cast<ImTextureID>(screenTex_), sz);
    updateKeyboardCaptureFromImage();
    drawScanlines(ImGui::GetItemRectMin(), sz);

    if (keyboardCaptured_) {
        const ImVec2 p0 = ImGui::GetItemRectMin();
        const ImVec2 p1 = ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddRect(p0, p1, ui::u32(ui::theme().accent), 0.0f, 0, 2.0f);
    }
}

// ---------------------------------------------------------------------------
// Terminal panel
// ---------------------------------------------------------------------------

void Application::drawLogContent() {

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
}

// ---------------------------------------------------------------------------
// CPU State panel
// ---------------------------------------------------------------------------

void Application::drawCpuContent() {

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
    // No instruction, even with the video chip holding the CPU, takes this long.
    for (int i = 0; i < 100'000 && (!stepMachine() || !cpu.complete()); ++i) {}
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
    termPrint((activeMachineName_.empty() ? std::string("Custom machine") : activeMachineName_)
              + "  |  " + machine_.cpu().cpuName());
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
    ccDebugTab_      = 0;   // show the disassembly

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
    ui["disasm_follow_pc"] = disasmFollowPC_;
    ui["mem_follow_pc"]    = memViewFollowPC_;
    ui["allow_rom_edit"]   = allowRomEdit_;

    json periphImages = json::object();
    for (auto* p : peripherals_) {
        if (!p->mountedImage().empty())
            periphImages[p->peripheralName()] = p->mountedImage();
    }
    ui["cc_split_x"]     = ccSplitX_;
    ui["cc_split_y"]     = ccSplitY_;
    ui["cc_debug_tab"]   = ccDebugTab_;
    ui["cc_machine_tab"] = ccMachineTab_;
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
    ui["ui_mode"]        = (uiMode_ == UIMode::Desk) ? "desk" : "command_center";
    ui["desk_scale"]     = deskScale_;
    ui["scanlines"]      = scanlines_;
    ui["joystick_port"]  = joyPort_;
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

    disasmFollowPC_  = ui.value("disasm_follow_pc",  disasmFollowPC_);
    memViewFollowPC_ = ui.value("mem_follow_pc",     memViewFollowPC_);
    allowRomEdit_    = ui.value("allow_rom_edit",    allowRomEdit_);

    uiMode_    = (ui.value("ui_mode", "desk") == "desk") ? UIMode::Desk : UIMode::CommandCenter;
    deskScale_ = ui.value("desk_scale", deskScale_);
    scanlines_ = ui.value("scanlines",  scanlines_);
    joyPort_   = std::clamp(ui.value("joystick_port", joyPort_), 0, machine_.joystickPorts());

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

    ccSplitX_   = ui.value("cc_split_x",   ccSplitX_);
    ccSplitY_   = ui.value("cc_split_y",   ccSplitY_);
    ccDebugTab_   = ui.value("cc_debug_tab",   ccDebugTab_);
    ccMachineTab_ = ui.value("cc_machine_tab", ccMachineTab_);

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
    armWarpLoad();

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
    applySavedSpeed(result);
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
    cyclesPerFrame_  = normalCyclesPerFrame();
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

// Warp load works through the machine's KERNAL hook while a disk is in the
// drive and the drive's warp switch is on.
void Application::armWarpLoad() {
    if (activePresetType_ == "c64" && drive1541_.warpEnabled() && !drive1541_.mountedImage().empty())
        machine_.enableWarpLoad([this] { return drive1541_.warpLoadInto(machine_.ram()); });
    else
        machine_.disableWarpLoad();
}

void Application::openFromCommandLine(int argc, char** argv) {
    std::string file;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const std::string value = i + 1 < argc ? argv[i + 1] : "";
        if (a == "--machine") {
            ++i;
            int found = -1;
            for (int p = 0; p < (int)presets_.size(); ++p)
                if (presets_[p].presetType == value) found = p;
            if (found < 0)                             std::fprintf(stderr, "Unknown machine: %s\n", value.c_str());
            else if (!presetRomsReady(presets_[found])) openPresetSetup(found);
            else                                       powerOnPreset(found);
        } else if (a == "--view") {
            ++i;
            uiMode_ = value == "command-center" ? UIMode::CommandCenter : UIMode::Desk;
        } else if (a.rfind("-psn_", 0) == 0) {
            // added by the macOS Finder
        } else if (!a.empty() && a[0] != '-') {
            file = a;
        } else {
            std::fprintf(stderr, "Unknown option: %s\n", a.c_str());
        }
    }
    if (!file.empty()) handleDroppedFile(file);
}

// A program handed over while the machine is still starting waits for BASIC.
void Application::runProgram(const std::string& path) {
    if (double(cycleCount_) < machine_.clockHz() * 3.5) {
        pendingProgram_ = path;
        showMachines_   = false;
        emulatorRun();
        return;
    }
    pendingProgram_.clear();
    std::ifstream f(path, std::ios::binary);
    const std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), {});
    const auto r = data.empty() ? MachineConfigResult{ false, "Could not read " + path }
                                : machine_.injectPrg(data);
    termPrint("[Program] " + r.message);
    if (!r.ok) { showError(r.message); return; }
    showMachines_ = false;
    emulatorRun();
}

// Configs from before v0.36 stored a fixed number of cycles per display frame
// (and the wrong one for the Spectrum). Those values mean "normal speed".
void Application::applySavedSpeed(const MachineConfigResult& r) {
    const int c = r.cyclesPerFrame;
    const bool oldDefault = c == 16'667 || c == 17'030 || c == 69'888;
    cyclesPerFrame_ = (c <= 0 || (r.hasPreset && oldDefault)) ? normalCyclesPerFrame() : c;
}

// Mount media on any peripheral and (for the 1541) arm the warp-load trap.
void Application::mountDriveImage(IPeripheral* p, const std::string& path) {
    if (!p->mount(path)) {
        termPrint(std::string("[") + p->mediaKind() + "] Mount failed: " + p->mountError());
        showError(std::string("Failed to mount on ") + p->peripheralName() + ":\n" + p->mountError());
        return;
    }
    termPrint(std::string("[") + p->mediaKind() + "] Mounted: " + path);
    if (p == static_cast<IPeripheral*>(&drive1541_)) armWarpLoad();
}

void Application::ejectMedia(IPeripheral* p) {
    p->eject();
    termPrint(std::string("[") + p->mediaKind() + "] Ejected " + p->peripheralName());
    if (p == static_cast<IPeripheral*>(&drive1541_)) armWarpLoad();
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

    if (ext == "prg") { runProgram(path); return; }

    for (IPeripheral* p : peripherals_) {
        for (const auto& e : p->mediaExtensions()) {
            if (e == ext) { mountDriveImage(p, path); return; }
        }
    }
    showError("Nothing on this machine takes ." + ext + " files.");
}

void Application::drawPeripheralEntry(IPeripheral* p) {
    ImGui::PushID(p);

    ImGui::TextDisabled("%s", p->peripheralName());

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
