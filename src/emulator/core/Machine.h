#pragma once

#include "emulator/core/Bus.h"
#include "emulator/core/IHasPanel.h"
#include "emulator/core/IBusDevice.h"
#include "emulator/core/ICPU.h"
#include "emulator/devices/CIA6526.h"
#include "emulator/devices/BankedMemory.h"
#include "emulator/devices/BankController.h"
#include "emulator/devices/C64IOSpace.h"
#include "emulator/devices/BankSelectPort.h"
#include "emulator/devices/ROM.h"
#include "emulator/devices/SwitchableRegion.h"
#include "emulator/devices/SID6581.h"
#include "emulator/devices/ULA.h"
#include "emulator/devices/VIC6566.h"
#include "emulator/devices/AppleIIVideo.h"
#include "emulator/devices/AppleIIIO.h"
#include "emulator/devices/AppleIIMemory.h"
#include "emulator/devices/PETVideo.h"
#include "emulator/devices/PIA6520.h"
#include "emulator/devices/VIA6522.h"
#include "emulator/devices/VIC6560.h"
#include "emulator/devices/DiskII.h"
#include "emulator/cpu/CPU6510.h"
#include "emulator/cpu/CPU8502.h"
#include "emulator/cpu/CPU65C02.h"
#include "emulator/cpu/CPUZ80.h"
#include "emulator/devices/EpyxFastLoad.h"
#include "emulator/devices/Memory.h"

#include "emulator/core/AudioSink.h"
#include "emulator/core/IKeyMapper.h"

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// Active screen framebuffer descriptor — returned by Machine::screenInfo()
struct ScreenInfo {
    int           width  = 0;
    int           height = 0;
    const uint8_t* pixels = nullptr;   // RGBA, width*height*4 bytes
    float         aspect = 1.0f;       // width of one pixel relative to its height
};

// Config save/load result
struct MachineConfigResult {
    bool        ok                 = false;
    std::string message;
    // Populated on load when a preset was restored; Application should apply these.
    bool        hasPreset          = false;
    std::string presetType;        // see Machine::buildPreset
    bool        keyMatrixTranspose = false;
    int         cyclesPerFrame     = 0;  // 0 = not stored in file (use caller's default)
};

// ---------------------------------------------------------------------------
// Machine — owns all emulator components and wires them together.
//
// selectCPU() switches the active CPU; cpu() always returns the active one.
//
// Default machine:
//   $0000–$FFFF   64 KB flat RAM  (Memory, catch-all)
//   $F000          CHAR_OUT debug port  (Bus::onCharOut callback)
//   $F100–$F1FF   CIA1  (MOS 6526) — Timer A + IRQ
//   $F200–$F2FF   CIA2  (MOS 6526) — stub
// ---------------------------------------------------------------------------
class Machine {
public:
    Machine();

    // -----------------------------------------------------------------------
    // CPU — active CPU exposed through ICPU interface
    // -----------------------------------------------------------------------
    ICPU& cpu()               { return *activeCpu_; }
    const ICPU& cpu() const   { return *activeCpu_; }

    // Switch active CPU by name (ICPU::cpuName()).
    // Returns true if the name matched a known CPU.
    bool selectCPU(const std::string& name);

    // -----------------------------------------------------------------------
    // Devices — direct typed access for Application UI panels
    // -----------------------------------------------------------------------
    Bus&     bus()    { return bus_; }
    Memory&  ram()    { return ram_; }
    CIA6526& cia1()   { return cia1_; }
    CIA6526& cia2()   { return cia2_; }
    VIC6566& vic()    { return vic_; }
    SID6581& sid()    { return sid_; }
    ULA&          ula()          { return ula_; }
    AppleIIVideo& appleIIVideo() { return appleIIVideo_; }
    AppleIIIO&    appleIIIO()    { return appleIIIO_;    }
    DiskII&       diskII()       { return diskII_;       }
    AppleIIMemory& appleIIMemory() { return appleIIMemory_; }
    VIC6560&      vic20Video()   { return vic6560_;      }
    PETVideo&     petVideo()     { return petVideo_;     }
    AudioSink&    audio()        { return audio_;        }
    CPU6510&       cpu6510()       { return cpu6510_; }
    CPUZ80&        cpuZ80()        { return cpuZ80_; }
    C64IOSpace&    c64IOSpace()    { return c64IOSpace_; }
    EpyxFastLoad&  epyxFastLoad()  { return epyxFastLoad_; }

    // Warp load: when the CPU reaches the KERNAL's disk-load routine, run the
    // handler instead. The handler puts the file in RAM and returns true, or
    // false if there is no such file; the KERNAL then finishes as it would
    // after a real load. Only works with a stock KERNAL.
    void enableWarpLoad(std::function<bool()> handler);
    void disableWarpLoad();
    bool isWarpLoadActive() const { return warpHandler_ != nullptr; }
    bool warpLoadSupported() const { return warpKernal_; }

    // Put a Commodore .prg file into memory as LOAD would, and type RUN if it
    // is a BASIC program. Works on the C64, VIC-20 and PET once BASIC is up.
    MachineConfigResult injectPrg(const std::vector<uint8_t>& prg);

    // Joystick 1 or 2. Bits: 0 up, 1 down, 2 left, 3 right, 4 fire.
    void setJoystick(int port, uint8_t bits);
    int  joystickPorts() const;

    // The preset in use ("" for a custom machine) and its real clock rate.
    const std::string& presetType() const { return preset_.name; }
    double clockHz() const { return clockHz_; }

    const CIA6526& cia1() const { return cia1_; }
    const VIC6566& vic()  const { return vic_;  }
    const SID6581& sid()  const { return sid_;  }
    const ULA&     ula()  const { return ula_;  }

    // Active screen (switches between VIC and ULA depending on preset)
    ScreenInfo screenInfo() const { return activeScreen_; }

    // -----------------------------------------------------------------------
    // Lifecycle
    // -----------------------------------------------------------------------
    void reset();

    // Advance one clock cycle: every chip, then the CPU. Returns false when a
    // chip had the bus and the CPU was held.
    bool tick();

    // -----------------------------------------------------------------------
    // Keyboard — route SDL key events to the active machine's keyboard hardware.
    // Set by each preset builder via keyHandler_ / clearKeysHandler_.
    // No-op when no keyboard is wired (generic machine or unknown preset).
    // -----------------------------------------------------------------------
    // sym is SDL_Keycode (int32_t) — passed as int to keep core SDL-free
    void keyEvent(int sym, bool pressed);
    void clearKeys();

    // -----------------------------------------------------------------------
    // Wiring
    // -----------------------------------------------------------------------
    void setCharOutCallback(std::function<void(uint8_t)> cb);

    // -----------------------------------------------------------------------
    // Config
    // -----------------------------------------------------------------------
    MachineConfigResult saveConfig(const std::string& path, int cyclesPerFrame = 0) const;
    MachineConfigResult loadConfig(const std::string& path);

    void resetAddressMap();   // restore default device wiring
    void setRomsWritable(bool writable);

    // Build one of the bundled machines from its ROM files.
    //   c64         kernal, basic, char
    //   vic20       kernal, basic, char
    //   pet         kernal, basic, edit, char
    //   spectrum48  rom
    //   apple2e     rom
    //   apple2plus  rom
    // Every ROM is read and checked before the current machine is touched, so
    // a bad path leaves it running. keyMatrixTranspose is for MEGA65 OpenROMs.
    using RomPaths = std::unordered_map<std::string, std::string>;
    MachineConfigResult buildPreset(const std::string& type, const RomPaths& roms,
                                    bool keyMatrixTranspose = false);

    // Dynamic ROM management
    // mountROM loads a file, owns the ROM object, and maps it on the bus.
    // Returns nullptr if the file cannot be opened.
    ROM* mountROM(uint16_t start, uint16_t end,
                  const std::string& label, const std::string& filePath);

    // Shared teardown called at the top of every preset builder.
    void clearForPreset();

    // unmountAt removes the bus entry at busIndex and, if the device is
    // dynamically owned (e.g. a ROM), frees it once no other entries reference it.
    void unmountAt(size_t busIndex);

    // mountBankedMemory creates N banks of bankSize bytes mapped at primaryStart–primaryEnd,
    // with a BankSelectPort at bankSelectAddr.  Writing to bankSelectAddr selects the bank.
    // Returns the BankedMemory pointer, or nullptr if the range is degenerate.
    BankedMemory* mountBankedMemory(uint16_t primaryStart, uint16_t primaryEnd,
                                    uint16_t bankSelectAddr, uint8_t numBanks);

    // Advanced bank switching ------------------------------------------------

    // Create a SwitchableRegion proxy at the given address range.
    // Use addRegionOption() to register child devices, then wire to a
    // BankController or call select() directly.
    SwitchableRegion* mountSwitchableRegion(uint16_t start, uint16_t end,
                                            const std::string& label);

    // Add a child device option to an existing SwitchableRegion.
    // dev may be any IBusDevice* already owned by the Machine, or nullptr (open bus).
    void addRegionOption(SwitchableRegion* region, IBusDevice* dev,
                         const std::string& optionLabel);

    // Create a BankController I/O byte at addr.
    BankController* mountBankController(uint16_t addr, const std::string& label);

    // Register a mapping: when ctrl receives value, call region->select(bankIndex).
    void addControllerMapping(BankController* ctrl, uint8_t value,
                              SwitchableRegion* region, uint8_t bankIndex);

    // All devices that have debug panels, regardless of bus layout.
    // Always includes the fixed chips (VIC, SID, CIA1/2) even when they are
    // not direct bus entries (e.g. inside C64IOSpace in preset mode).
    struct PanelEntry {
        std::string  label;
        IBusDevice*  device;  // for identification, map keys, statusLine, deviceName
        IHasPanel*   panel;   // for drawPanel — same object as device, different interface
    };
    std::vector<PanelEntry> panelDevices();

    // Look up a device pointer by its config ID ("vic", "sid", "cia1", etc.)
    // Returns nullptr for "char_out" and unknown IDs.
    IBusDevice* deviceForId(const std::string& id);
    const char* idForDevice(const IBusDevice* dev) const;

private:
    Memory       ram_;
    CIA6526      cia1_;
    CIA6526      cia2_;
    VIC6566      vic_;
    SID6581      sid_;
    ULA          ula_;
    AppleIIVideo appleIIVideo_;
    AppleIIIO    appleIIIO_;
    DiskII       diskII_;
    AppleIIMemory appleIIMemory_;
    VIC6560      vic6560_;
    PETVideo     petVideo_;
    VIA6522      via1_{"VIA 1"};
    VIA6522      via2_{"VIA 2"};
    PIA6520      pia1_{"PIA 1"};
    PIA6520      pia2_{"PIA 2"};
    C64IOSpace   c64IOSpace_;   // pre-wired to the four fixed chips above
    EpyxFastLoad epyxFastLoad_; // cartridge slot — wired into bus by buildC64Preset

    CPU6510  cpu6510_;
    CPU6502  cpu6502_;
    CPU8502  cpu8502_;
    CPU65C02 cpu65c02_;
    CPUZ80   cpuZ80_;
    ICPU*    activeCpu_ = &cpu8502_;

    Bus bus_;

    ScreenInfo activeScreen_;

    void buildDefaultMap();
    void installAppleIIKeyHandler();
    void installC64Keyboard(bool transpose);
    IBusDevice* ramWindow(uint16_t base);
    void mapRam(uint16_t start, uint16_t end, const std::string& label);
    void runWarpLoad();

    // Preset builders. The ROMs have been loaded and size-checked.
    using LoadedRoms = std::unordered_map<std::string, ROM*>;
    MachineConfigResult loadConfigFile(const std::string& path);
    void buildC64(const LoadedRoms& roms, bool transpose);
    void buildVic20(const LoadedRoms& roms);
    void buildPet(const LoadedRoms& roms);
    void buildSpectrum(const LoadedRoms& roms);

    // Interrupt lines and speaker of the machine in use. IRQ is a level, NMI
    // an edge.
    std::function<bool()>  irqLine_;
    std::function<bool()>  nmiLine_;
    std::function<float()> speaker_;
    bool      nmiPrev_   = false;
    bool      vicActive_ = true;
    double    clockHz_   = 1'000'000.0;
    AudioSink audio_;

    std::function<bool()> warpHandler_;
    bool                  warpKernal_ = false;

    uint8_t matrix_[10] = {};      // VIC-20 / PET keys, active low, by row
    uint8_t joy_[3]     = {};      // active high; index 1 and 2

    std::vector<std::unique_ptr<IBusDevice>> dynamicDevices_;

    // Active preset, consumed by saveConfig.
    struct PresetState {
        std::string name;
        RomPaths    roms;
        bool        keyMatrixTranspose = false;
    };
    bool        hasPreset_ = false;
    PresetState preset_;

    // Fixed devices that are active in the current preset — clocked, reset,
    // and shown in panelDevices().  Set by each preset builder / buildDefaultMap.
    std::vector<IBusDevice*> activeFixedDevices_;

    // Keyboard routing — set by each preset builder to route SDL key events
    // to the appropriate hardware chip.
    std::unique_ptr<IKeyMapper> keyMapper_;
};
