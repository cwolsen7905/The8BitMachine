#include "emulator/core/Machine.h"
#include "emulator/devices/MatrixKeyMapper.h"
#include <SDL.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <fstream>
#include <unordered_set>
#include <sstream>
#include <iomanip>

// ---------------------------------------------------------------------------
// LambdaKeyMapper — wraps ad-hoc key handler lambdas behind IKeyMapper so
// the Apple II handler doesn't need its own concrete mapper class.
// ---------------------------------------------------------------------------
namespace {
class LambdaKeyMapper : public IKeyMapper {
public:
    LambdaKeyMapper(std::function<void(int, bool)> key, std::function<void()> clear)
        : key_(std::move(key)), clear_(std::move(clear)) {}
    void keyEvent(int sym, bool pressed) override { key_(sym, pressed); }
    void clearKeys() override { clear_(); }
private:
    std::function<void(int, bool)> key_;
    std::function<void()>          clear_;
};
} // namespace

Machine::Machine()
    : appleIIMemory_(ram_, appleIIIO_.switches())
    , c64IOSpace_(&vic_, &sid_, &cia1_, &cia2_)
{
    // Fixed chips are always clocked directly in Machine::clock(); the bus
    // must not also clock them or they'd run at double speed in default mode.
    bus_.setNoAutoClk(&vic_);
    bus_.setNoAutoClk(&sid_);
    bus_.setNoAutoClk(&cia1_);
    bus_.setNoAutoClk(&cia2_);
    bus_.setNoAutoClk(&ula_);
    bus_.setNoAutoClk(&appleIIVideo_);
    bus_.setNoAutoClk(&appleIIIO_);
    bus_.setNoAutoClk(&vic6560_);
    bus_.setNoAutoClk(&via1_);
    bus_.setNoAutoClk(&via2_);

    buildDefaultMap();
    cpu6510_.connectBus(&bus_);
    cpu6502_.connectBus(&bus_);
    cpu8502_.connectBus(&bus_);
    cpu65c02_.connectBus(&bus_);
    cpuZ80_.connectBus(&bus_);
    vic_.connectBus(&bus_);
    ula_.connectBus(&bus_);
    appleIIVideo_.connect(&appleIIIO_, &appleIIMemory_);
    appleIIMemory_.diskPresent = [this] { return !diskII_.mountedImage().empty(); };
    cia2_.onPortA = [this](uint8_t pins) { vic_.setBank(~pins & 3); };
}

// ---------------------------------------------------------------------------
// Presets
// ---------------------------------------------------------------------------

namespace {
struct RomSpec { const char* key; const char* label; std::vector<size_t> sizes; };
struct PresetSpec { const char* type; const char* name; double hz; std::vector<RomSpec> roms; };

const std::vector<PresetSpec>& presetSpecs() {
    static const std::vector<PresetSpec> specs = {
        { "c64", "Commodore 64", 1'022'727.0, {
            { "kernal", "KERNAL ROM", { 0x2000 } }, { "basic", "BASIC ROM", { 0x2000 } },
            { "char", "character ROM", { 0x1000 } } } },
        { "vic20", "Commodore VIC-20", 1'022'727.0, {
            { "kernal", "KERNAL ROM", { 0x2000 } }, { "basic", "BASIC ROM", { 0x2000 } },
            { "char", "character ROM", { 0x1000 } } } },
        { "pet", "Commodore PET", 1'000'000.0, {
            { "kernal", "KERNAL ROM", { 0x1000 } }, { "basic", "BASIC ROM", { 0x2000, 0x3000 } },
            { "edit", "editor ROM", { 0x0800 } }, { "char", "character ROM", { 0x0800, 0x1000 } } } },
        { "spectrum48", "ZX Spectrum 48K", 3'500'000.0, { { "rom", "Spectrum ROM", { 0x4000 } } } },
        { "apple2e",    "Apple IIe",  1'020'484.0, { { "rom", "Apple IIe ROM", {} } } },
        { "apple2plus", "Apple II+",  1'020'484.0, { { "rom", "Apple II+ ROM", {} } } },
    };
    return specs;
}

std::string sizeText(size_t n) { return n % 1024 ? std::to_string(n) + " bytes" : std::to_string(n / 1024) + " KB"; }
} // namespace

MachineConfigResult Machine::buildPreset(const std::string& type, const RomPaths& paths,
                                         bool transpose) {
    const PresetSpec* spec = nullptr;
    for (const auto& s : presetSpecs()) if (type == s.type) spec = &s;
    if (!spec) return { false, "[Config] Error: unknown preset '" + type + "'" };

    // Read and check everything first; the running machine is untouched if
    // any of it fails.
    std::vector<std::unique_ptr<ROM>> loaded;
    LoadedRoms roms;
    for (const auto& r : spec->roms) {
        const auto it = paths.find(r.key);
        const std::string path = it == paths.end() ? "" : it->second;
        auto rom = std::make_unique<ROM>(r.label);
        if (path.empty() || !rom->loadFromFile(path))
            return { false, "Cannot load the " + std::string(r.label) + ": "
                            + (path.empty() ? "no file chosen" : path) };
        const size_t n = rom->dataSize();
        if (!r.sizes.empty() && std::find(r.sizes.begin(), r.sizes.end(), n) == r.sizes.end()) {
            std::string want;
            for (size_t s : r.sizes) want += (want.empty() ? "" : " or ") + sizeText(s);
            return { false, "The " + std::string(r.label) + " should be " + want + ", but "
                            + path + " is " + sizeText(n) + "." };
        }
        roms[r.key] = rom.get();
        loaded.push_back(std::move(rom));
    }
    const bool apple = type == "apple2e" || type == "apple2plus";
    if (apple) {
        const std::string err = appleIIMemory_.loadRom(roms["rom"]->data(), type == "apple2e");
        if (!err.empty()) return { false, err };
    }

    clearForPreset();
    for (auto& r : loaded) dynamicDevices_.push_back(std::move(r));
    clockHz_ = spec->hz;
    audio_.setClock(clockHz_);

    if      (type == "c64")        buildC64(roms, transpose);
    else if (type == "vic20")      buildVic20(roms);
    else if (type == "pet")        buildPet(roms);
    else if (type == "spectrum48") buildSpectrum(roms);
    else {
        const bool iie = type == "apple2e";
        bus_.addDevice(0xC0E0, 0xC0EF, &diskII_,        "Disk II $C0E0-$C0EF");
        bus_.addDevice(0xC000, 0xC0FF, &appleIIIO_,     "I/O $C000-$C0FF");
        bus_.addDevice(0x0000, 0xFFFF, &appleIIMemory_, "RAM and ROM $0000-$FFFF");
        appleIIIO_.setModelIIe(iie);
        activeFixedDevices_ = { &appleIIVideo_, &appleIIIO_ };
        activeCpu_    = iie ? static_cast<ICPU*>(&cpu65c02_) : &cpu6502_;
        activeScreen_ = { AppleIIVideo::WIDTH, AppleIIVideo::HEIGHT,
                          appleIIVideo_.framebuffer(), AppleIIVideo::PIXEL_ASPECT };
        speaker_ = [this] { return appleIIIO_.audio(); };
        installAppleIIKeyHandler();
    }

    hasPreset_ = true;
    preset_    = { type, paths, transpose };
    reset();
    return { true, std::string(spec->name) + " ready." };
}

IBusDevice* Machine::ramWindow(uint16_t base) {
    dynamicDevices_.push_back(std::make_unique<RamWindow>(ram_, base));
    return dynamicDevices_.back().get();
}

void Machine::mapRam(uint16_t start, uint16_t end, const std::string& label) {
    bus_.addDevice(start, end, start == 0 ? static_cast<IBusDevice*>(&ram_) : ramWindow(start), label);
}

void Machine::installC64Keyboard(bool transpose) {
    auto mapper = std::make_unique<MatrixKeyMapper>(MatrixKeyMapper::c64(),
        [this, transpose](int pa, int pb, bool down) {
            if (transpose) cia1_.setKey(pb, pa, down);
            else           cia1_.setKey(pa, pb, down);
        },
        [this] { cia1_.clearAllKeys(); });
    mapper->onRestore = [this] { activeCpu_->nmi(); };
    keyMapper_ = std::move(mapper);
}

void Machine::buildC64(const LoadedRoms& roms, bool transpose) {
    ROM* kernal  = roms.at("kernal");
    ROM* basic   = roms.at("basic");
    ROM* charRom = roms.at("char");

    // Banked regions go on the bus before the catch-all RAM. Stores always
    // reach the RAM under a ROM, whatever is showing for reads.
    IBusDevice* ramA = ramWindow(0xA000);
    IBusDevice* ramD = ramWindow(0xD000);
    IBusDevice* ramE = ramWindow(0xE000);

    SwitchableRegion* regionA = mountSwitchableRegion(0xA000, 0xBFFF, "BASIC/RAM $A000-$BFFF");
    regionA->addOption(ramA,  "RAM");
    regionA->addOption(basic, "BASIC ROM");
    regionA->setWriteThrough(1, ramA);

    SwitchableRegion* regionD = mountSwitchableRegion(0xD000, 0xDFFF, "IO/CHAR/RAM $D000-$DFFF");
    regionD->addOption(ramD,         "RAM");
    regionD->addOption(charRom,      "CHAR ROM");
    regionD->addOption(&c64IOSpace_, "I/O (VIC+SID+CIA)");
    regionD->setWriteThrough(1, ramD);

    SwitchableRegion* regionE = mountSwitchableRegion(0xE000, 0xFFFF, "KERNAL/RAM $E000-$FFFF");
    regionE->addOption(ramE,   "RAM");
    regionE->addOption(kernal, "KERNAL ROM");
    regionE->setWriteThrough(1, ramE);

    // Cartridge slot: shows RAM while empty.
    epyxFastLoad_.setRam(&ram_);
    bus_.addDevice(0x8000, 0x9FFF, &epyxFastLoad_, "Cartridge ROML $8000-$9FFF");
    c64IOSpace_.setCartridge(&epyxFastLoad_);
    mapRam(0x0000, 0xFFFF, "RAM $0000-$FFFF");

    // 6510 port bits 0-2 (LORAM, HIRAM, CHAREN) choose what is visible.
    cpu6510_.onIOWrite = [regionA, regionD, regionE](uint8_t data, uint8_t dir) {
        const uint8_t eff    = (data & dir) | (~dir & 0xFF);
        const bool    loram  = (eff & 0x01) != 0;
        const bool    hiram  = (eff & 0x02) != 0;
        const bool    charen = (eff & 0x04) != 0;
        regionA->select((hiram && loram) ? 1 : 0);
        regionE->select(hiram ? 1 : 0);
        regionD->select(!(hiram || loram) ? 0 : charen ? 2 : 1);
    };

    activeCpu_ = &cpu6510_;
    activeFixedDevices_ = { &vic_, &sid_, &cia1_, &cia2_ };
    vic_.connectMemory(&ram_, charRom);
    vicActive_ = true;
    irqLine_ = [this] { return vic_.irqAsserted() || cia1_.irqAsserted(); };
    nmiLine_ = [this] { return cia2_.irqAsserted(); };
    installC64Keyboard(transpose);
    activeScreen_ = { VIC6566::WIDTH, VIC6566::HEIGHT, vic_.framebuffer() };

    // The warp-load addresses below are only right for the stock KERNAL.
    warpKernal_ = kernal->read(0x14BF) == 0xA6 && kernal->read(0x14C0) == 0xB9
               && kernal->read(0x15A9) == 0x18 && kernal->read(0x15AA) == 0xA6
               && kernal->read(0x1704) == 0xA9 && kernal->read(0x1705) == 0x04;
}

void Machine::buildVic20(const LoadedRoms& roms) {
    mapRam(0x0000, 0x03FF, "RAM $0000-$03FF");
    mapRam(0x1000, 0x1FFF, "RAM $1000-$1FFF");
    bus_.addDevice(0x8000, 0x8FFF, roms.at("char"),   "Character ROM $8000-$8FFF");
    bus_.addDevice(0x9000, 0x900F, &vic6560_,         "VIC 6560 $9000-$900F");
    bus_.addDevice(0x9110, 0x911F, &via1_,            "VIA 1 $9110-$911F");
    bus_.addDevice(0x9120, 0x912F, &via2_,            "VIA 2 $9120-$912F");
    mapRam(0x9400, 0x97FF, "Colour RAM $9400-$97FF");
    mapRam(0xA000, 0xBFFF, "Cartridge RAM $A000-$BFFF");
    bus_.addDevice(0xC000, 0xDFFF, roms.at("basic"),  "BASIC ROM $C000-$DFFF");
    bus_.addDevice(0xE000, 0xFFFF, roms.at("kernal"), "KERNAL ROM $E000-$FFFF");

    // VIA 2 scans the keyboard: port B drives columns, port A reads rows.
    // Joystick right shares a column line; the rest are on VIA 1 port A.
    via2_.readA = [this] {
        const uint8_t cols = via2_.portBPins();
        uint8_t v = 0xFF;
        for (int row = 0; row < 8; ++row)
            if (uint8_t(~matrix_[row]) & uint8_t(~cols)) v &= uint8_t(~(1 << row));
        return v;
    };
    via2_.readB = [this] { return uint8_t((joy_[1] & 0x08) ? 0x7F : 0xFF); };
    via1_.readA = [this] {
        uint8_t v = 0xFF;
        if (joy_[1] & 0x01) v &= uint8_t(~0x04);
        if (joy_[1] & 0x02) v &= uint8_t(~0x08);
        if (joy_[1] & 0x04) v &= uint8_t(~0x10);
        if (joy_[1] & 0x10) v &= uint8_t(~0x20);
        return v;
    };
    irqLine_ = [this] { return via2_.irqAsserted(); };
    nmiLine_ = [this] { return via1_.irqAsserted(); };
    speaker_ = [this] { return vic6560_.audio(); };

    auto mapper = std::make_unique<MatrixKeyMapper>(MatrixKeyMapper::vic20(),
        [this](int row, int col, bool down) {
            if (down) matrix_[row] &= uint8_t(~(1 << col)); else matrix_[row] |= uint8_t(1 << col);
        },
        [this] { std::fill(std::begin(matrix_), std::end(matrix_), 0xFF); });
    mapper->onRestore = [this] { via1_.setCA1(false); via1_.setCA1(true); };
    keyMapper_ = std::move(mapper);

    vic6560_.connectMemory(&ram_, roms.at("char"));
    activeCpu_ = &cpu6502_;
    activeFixedDevices_ = { &vic6560_, &via1_, &via2_ };
    activeScreen_ = { VIC6560::WIDTH, VIC6560::HEIGHT, vic6560_.framebuffer(), VIC6560::PIXEL_ASPECT };
}

void Machine::buildPet(const LoadedRoms& roms) {
    const ROM* basic = roms.at("basic");
    const uint16_t basicStart = basic->dataSize() == 0x3000 ? 0xB000 : 0xC000;
    mapRam(0x0000, 0x7FFF, "RAM $0000-$7FFF");
    mapRam(0x8000, 0x83FF, "Screen RAM $8000-$83FF");
    bus_.addDevice(basicStart, 0xDFFF, roms.at("basic"), "BASIC ROM");
    bus_.addDevice(0xE000, 0xE7FF, roms.at("edit"),   "Editor ROM $E000-$E7FF");
    bus_.addDevice(0xE810, 0xE813, &pia1_,            "PIA 1 $E810-$E813");
    bus_.addDevice(0xE820, 0xE823, &pia2_,            "PIA 2 $E820-$E823");
    bus_.addDevice(0xE840, 0xE84F, &via1_,            "VIA $E840-$E84F");
    bus_.addDevice(0xF000, 0xFFFF, roms.at("kernal"), "KERNAL ROM $F000-$FFFF");

    // PIA 1 scans the keyboard: port A picks one of ten rows, port B reads it.
    pia1_.readB = [this] {
        const int row = pia1_.pins(0) & 0x0F;
        return row < 10 ? matrix_[row] : uint8_t(0xFF);
    };
    // Vertical retrace is the 60 Hz interrupt, and VIA port B bit 5.
    petVideo_.onRetrace = [this](bool level) { pia1_.setC1(1, level); };
    via1_.readB    = [this] { return uint8_t(petVideo_.inRetrace() ? 0xDF : 0xFF); };
    via1_.onOutput = [this] { petVideo_.setLowerCase(via1_.ca2()); };
    irqLine_ = [this] { return pia1_.irqAsserted() || pia2_.irqAsserted() || via1_.irqAsserted(); };
    speaker_ = [this] { return via1_.srFreeRun() ? (via1_.cb2() ? 0.3f : -0.3f) : 0.0f; };

    keyMapper_ = std::make_unique<MatrixKeyMapper>(MatrixKeyMapper::pet(),
        [this](int row, int col, bool down) {
            if (down) matrix_[row] &= uint8_t(~(1 << col)); else matrix_[row] |= uint8_t(1 << col);
        },
        [this] { std::fill(std::begin(matrix_), std::end(matrix_), 0xFF); });

    petVideo_.connectMemory(&ram_, roms.at("char"));
    activeCpu_ = &cpu6502_;
    activeFixedDevices_ = { &petVideo_, &via1_ };
    activeScreen_ = { PETVideo::WIDTH, PETVideo::HEIGHT, petVideo_.framebuffer() };
}

void Machine::buildSpectrum(const LoadedRoms& roms) {
    bus_.addDevice(0x0000, 0x3FFF, roms.at("rom"), "Spectrum ROM $0000-$3FFF");
    mapRam(0x4000, 0xFFFF, "RAM $4000-$FFFF");
    cpuZ80_.setPortHandlers(
        [this](uint16_t port) -> uint8_t { return ula_.portRead(port); },
        [this](uint16_t port, uint8_t val) { ula_.portWrite(port, val); });
    irqLine_ = [this] { return ula_.irqAsserted(); };
    speaker_ = [this] { return ula_.audio(); };
    keyMapper_ = std::make_unique<MatrixKeyMapper>(MatrixKeyMapper::spectrum(),
        [this](int row, int bit, bool down) { ula_.setKey(row, bit, down); },
        [this] { ula_.clearAllKeys(); });
    activeCpu_ = &cpuZ80_;
    activeFixedDevices_ = { &ula_ };
    activeScreen_ = { ULA::WIDTH, ULA::HEIGHT, ula_.framebuffer() };
}

// ---------------------------------------------------------------------------
// Joysticks
// ---------------------------------------------------------------------------

int Machine::joystickPorts() const {
    if (preset_.name == "c64") return 2;
    if (preset_.name == "pet") return 0;
    return 1;
}

void Machine::setJoystick(int port, uint8_t bits) {
    if (port < 1 || port > 2) return;
    joy_[port] = bits;
    const std::string& p = preset_.name;
    if (p.empty() || p == "c64") {
        if (port == 1) cia1_.setJoystickB(uint8_t(~bits));
        else           cia1_.setJoystickA(uint8_t(~bits));
    } else if (p == "spectrum48" && port == 1) {
        ula_.setKempston(uint8_t(((bits & 0x08) >> 3) | ((bits & 0x04) >> 1)
                               | ((bits & 0x02) << 1) | ((bits & 0x01) << 3) | (bits & 0x10)));
    } else if ((p == "apple2e" || p == "apple2plus") && port == 1) {
        appleIIIO_.setPaddle(0, (bits & 0x04) ? 0 : (bits & 0x08) ? 255 : 127);
        appleIIIO_.setPaddle(1, (bits & 0x01) ? 0 : (bits & 0x02) ? 255 : 127);
        appleIIIO_.setButton(0, bits & 0x10);
    }
}

// ---------------------------------------------------------------------------
// Program injection
// ---------------------------------------------------------------------------

MachineConfigResult Machine::injectPrg(const std::vector<uint8_t>& prg) {
    // Where each machine keeps its BASIC pointers and keyboard queue.
    struct Layout { const char* type; uint16_t txttab, vartab, queueLen, queue; };
    static constexpr Layout kLayouts[] = {
        { "c64",   0x2B, 0x2D, 0xC6, 0x0277 },
        { "vic20", 0x2B, 0x2D, 0xC6, 0x0277 },
        { "pet",   0x28, 0x2A, 0x9E, 0x026F },
    };
    const Layout* l = nullptr;
    for (const auto& k : kLayouts) if (preset_.name == k.type) l = &k;
    if (!l) return { false, "Only the Commodore machines take .prg programs." };
    if (prg.size() < 3) return { false, "This .prg file is empty." };

    const uint16_t fileAddr = uint16_t(prg[0] | prg[1] << 8);
    const uint16_t basicStart = uint16_t(ram_.read(l->txttab) | ram_.read(uint16_t(l->txttab + 1)) << 8);
    if (basicStart < 0x0400)
        return { false, "BASIC is not running yet. Start the machine, wait for READY, then try again." };

    // A BASIC program saved on a machine with a different memory size is
    // moved to where this one keeps its programs, as LOAD does.
    const bool isBasic = fileAddr == 0x0801 || fileAddr == 0x1001 || fileAddr == 0x0401 || fileAddr == 0x1201;
    const uint16_t addr = isBasic ? basicStart : fileAddr;
    const size_t   n    = prg.size() - 2;
    if (addr + n > 0x10000) return { false, "This program runs past the end of memory." };
    for (size_t i = 0; i < n; ++i) {
        const uint16_t a = uint16_t(addr + i);
        bus_.write(a, prg[i + 2]);
        const bool io = preset_.name == "c64" && a >= 0xD000 && a < 0xE000;
        if (!io && preset_.name != "c64" && bus_.peek(a) != prg[i + 2])
            return { false, "This program needs more memory than the machine has." };
    }
    if (!isBasic) {
        if (preset_.name == "vic20" && fileAddr == 0xA000) {
            activeCpu_->reset();                        // a cartridge starts itself
            return { true, "Cartridge started." };
        }
        return { true, "Program loaded. Start it with SYS " + std::to_string(fileAddr) + "." };
    }

    uint16_t line = addr;                               // rebuild the line links
    while (line < addr + n && ram_.read(uint16_t(line + 1)) != 0) {
        uint16_t p = uint16_t(line + 4);
        while (p < addr + n && ram_.read(p) != 0) ++p;
        ++p;
        ram_.write(line, uint8_t(p));
        ram_.write(uint16_t(line + 1), uint8_t(p >> 8));
        line = p;
    }
    const uint16_t end = uint16_t(addr + n);
    for (int i = 0; i < 3; ++i) {                       // VARTAB, ARYTAB, STREND
        ram_.write(uint16_t(l->vartab + i * 2),     uint8_t(end));
        ram_.write(uint16_t(l->vartab + i * 2 + 1), uint8_t(end >> 8));
    }
    static const char kRun[] = "RUN\r";
    for (int i = 0; i < 4; ++i) ram_.write(uint16_t(l->queue + i), uint8_t(kRun[i]));
    ram_.write(l->queueLen, 4);
    return { true, "Program loaded and started." };
}

// ---------------------------------------------------------------------------
// Apple II keyboard — sends characters, not key positions. Letters arrive in
// capitals, as with Caps Lock down, because the ROMs' BASIC wants them; the
// host's Caps Lock switches an IIe to lower case.
// ---------------------------------------------------------------------------
void Machine::installAppleIIKeyHandler() {
    auto shiftHeld = std::make_shared<bool>(false);
    auto ctrlHeld  = std::make_shared<bool>(false);
    auto lowerCase = std::make_shared<bool>(false);
    auto held      = std::make_shared<std::unordered_set<int>>();

    keyMapper_ = std::make_unique<LambdaKeyMapper>(
        [this, shiftHeld, ctrlHeld, lowerCase, held](int sym, bool pressed) {
        // Track modifier keys
        if (sym == SDLK_LSHIFT || sym == SDLK_RSHIFT) { *shiftHeld = pressed; return; }
        if (sym == SDLK_LCTRL  || sym == SDLK_RCTRL)  { *ctrlHeld  = pressed; return; }
        if (sym == SDLK_LALT) { appleIIIO_.setButton(0, pressed); return; }   // Open Apple
        if (sym == SDLK_RALT) { appleIIIO_.setButton(1, pressed); return; }   // Closed Apple
        if (sym == SDLK_CAPSLOCK) {
            if (pressed && appleIIIO_.isIIe()) *lowerCase = !*lowerCase;
            return;
        }
        if (pressed) held->insert(sym); else held->erase(sym);
        appleIIIO_.setKeyDown(!held->empty());
        if (!pressed) return;

        uint8_t ascii = 0;

        // Special keys
        switch (sym) {
            case SDLK_RETURN:    ascii = 0x0D; break;
            case SDLK_BACKSPACE: ascii = 0x08; break;
            case SDLK_ESCAPE:    ascii = 0x1B; break;
            case SDLK_TAB:       ascii = 0x09; break;
            case SDLK_LEFT:      ascii = 0x08; break;
            case SDLK_RIGHT:     ascii = 0x15; break;
            case SDLK_UP:        ascii = 0x0B; break;
            case SDLK_DOWN:      ascii = 0x0A; break;
            default: break;
        }

        if (!ascii && sym >= 'a' && sym <= 'z') {
            if (*ctrlHeld)
                ascii = static_cast<uint8_t>(sym & 0x1F);
            else if (*shiftHeld || !*lowerCase)
                ascii = static_cast<uint8_t>(sym - 32);  // uppercase
            else
                ascii = static_cast<uint8_t>(sym);
        }

        // Printable non-letter keys
        if (!ascii && sym >= 0x20 && sym < 0x7F) {
            if (*shiftHeld) {
                switch (sym) {
                    case '1': ascii = '!'; break;  case '2': ascii = '@'; break;
                    case '3': ascii = '#'; break;  case '4': ascii = '$'; break;
                    case '5': ascii = '%'; break;  case '6': ascii = '^'; break;
                    case '7': ascii = '&'; break;  case '8': ascii = '*'; break;
                    case '9': ascii = '('; break;  case '0': ascii = ')'; break;
                    case '-': ascii = '_'; break;  case '=': ascii = '+'; break;
                    case '[': ascii = '{'; break;  case ']': ascii = '}'; break;
                    case ';': ascii = ':'; break;  case '\'':ascii = '"'; break;
                    case ',': ascii = '<'; break;  case '.': ascii = '>'; break;
                    case '/': ascii = '?'; break;  case '\\':ascii = '|'; break;
                    case '`': ascii = '~'; break;
                    default:  ascii = static_cast<uint8_t>(sym); break;
                }
            } else {
                ascii = static_cast<uint8_t>(sym);
            }
        }

        if (ascii) appleIIIO_.pressKey(ascii);
        },
        [this, shiftHeld, ctrlHeld, held]() {
            *shiftHeld = *ctrlHeld = false;
            held->clear();
            appleIIIO_.setKeyDown(false);
            appleIIIO_.setButton(0, false);
            appleIIIO_.setButton(1, false);
        }
    );
}

void Machine::buildDefaultMap() {
    activeFixedDevices_ = { &vic_, &sid_, &cia1_, &cia2_ };
    installC64Keyboard(false);
    vic_.connectMemory(nullptr, nullptr);
    vicActive_ = true;
    irqLine_   = [this] { return vic_.irqAsserted() || cia1_.irqAsserted(); };
    nmiLine_   = [this] { return cia2_.irqAsserted(); };
    clockHz_   = 1'000'000.0;
    activeScreen_ = { VIC6566::WIDTH, VIC6566::HEIGHT, vic_.framebuffer() };
    // Bus iterates entries in registration order — higher-priority devices
    // must be registered first so they shadow the catch-all RAM entry.
    bus_.addDevice(0xD000, 0xD3FF, &vic_,  "VIC-IIe $D000–$D3FF");
    bus_.addDevice(0xD400, 0xD7FF, &sid_,  "SID $D400–$D7FF");
    bus_.addDevice(0xF100, 0xF1FF, &cia1_, "CIA1 $F100–$F1FF");
    bus_.addDevice(0xF200, 0xF2FF, &cia2_, "CIA2 $F200–$F2FF");
    // The null device is what makes $F000 the CHAR_OUT port (see Bus).
    bus_.addDevice(0xF000, 0xF000, nullptr, "CHAR_OUT $F000 (debug port)");
    // RAM covers everything else — vectors at $FFFC/$FFFD live here too.
    bus_.addDevice(0x0000, 0xFFFF, &ram_,  "RAM  $0000–$FFFF");
}

void Machine::setRomsWritable(bool writable) {
    for (auto& dev : dynamicDevices_) {
        if (ROM* rom = dynamic_cast<ROM*>(dev.get()))
            rom->setWritable(writable);
    }
}

void Machine::resetAddressMap() {
    clearForPreset();
    activeCpu_ = &cpu8502_;
    buildDefaultMap();
}

ROM* Machine::mountROM(uint16_t start, uint16_t end,
                       const std::string& label, const std::string& filePath) {
    auto rom = std::make_unique<ROM>(label);
    if (!rom->loadFromFile(filePath)) return nullptr;
    ROM* ptr = rom.get();
    dynamicDevices_.push_back(std::move(rom));
    bus_.addDevice(start, end, ptr, label);
    return ptr;
}

// Return every part to its unwired power-on state. Nothing of the previous
// machine may survive: callbacks hold pointers into dynamicDevices_, and a SID
// left with a note on would drone over the next machine.
void Machine::clearForPreset() {
    hasPreset_ = false;
    preset_    = {};
    cpu6510_.onIOWrite = nullptr;
    bus_.clearDevices();
    activeFixedDevices_.clear();
    keyMapper_ = nullptr;
    irqLine_ = nullptr;
    nmiLine_ = nullptr;
    speaker_ = nullptr;
    nmiPrev_ = false;
    vicActive_ = false;
    disableWarpLoad();
    warpKernal_ = false;
    vic_.connectMemory(nullptr, nullptr);
    vic6560_.connectMemory(nullptr, nullptr);
    petVideo_.connectMemory(nullptr, nullptr);
    petVideo_.onRetrace = nullptr;
    cpuZ80_.setPortHandlers(nullptr, nullptr);
    for (VIA6522* v : { &via1_, &via2_ }) { v->readA = nullptr; v->readB = nullptr; v->onOutput = nullptr; }
    for (PIA6520* p : { &pia1_, &pia2_ }) { p->readA = nullptr; p->readB = nullptr; }
    epyxFastLoad_.eject();
    c64IOSpace_.setCartridge(nullptr);
    std::fill(std::begin(matrix_), std::end(matrix_), 0xFF);
    std::fill(std::begin(joy_), std::end(joy_), 0);
    cia1_.disconnectAllIEC();
    cia2_.disconnectAllIEC();
    cia1_.clearAllKeys();
    ula_.clearAllKeys();
    dynamicDevices_.clear();
    ram_.reset();
    sid_.reset();
    vic_.reset();
    cia1_.reset();
    cia2_.reset();
    audio_.clear();
}

// ---------------------------------------------------------------------------
// Warp load
// ---------------------------------------------------------------------------

namespace {
// Stock C64 KERNAL (901227): the LOAD routine once it has settled on a serial
// device and a non-empty name, its success exit, and "file not found".
constexpr uint16_t kLoadSerial = 0xF4BF, kLoadDone = 0xF5A9, kFileNotFound = 0xF704;
}

void Machine::enableWarpLoad(std::function<bool()> handler) {
    warpHandler_ = warpKernal_ ? std::move(handler) : nullptr;
}
void Machine::disableWarpLoad() { warpHandler_ = nullptr; }

void Machine::runWarpLoad() {
    if (!(cpu6510_.ioData() & 0x02) || ram_.read(0x93) != 0) return;   // KERNAL hidden, or VERIFY
    cpu6510_.PC = warpHandler_() ? kLoadDone : kFileNotFound;
}

BankedMemory* Machine::mountBankedMemory(uint16_t primaryStart, uint16_t primaryEnd,
                                          uint16_t bankSelectAddr, uint8_t numBanks) {
    if (primaryEnd < primaryStart) return nullptr;
    const uint32_t bankSize = static_cast<uint32_t>(primaryEnd - primaryStart) + 1;

    auto mem  = std::make_unique<BankedMemory>(numBanks, bankSize);
    auto port = std::make_unique<BankSelectPort>(mem.get());

    BankedMemory* memPtr  = mem.get();
    BankSelectPort* portPtr = port.get();

    dynamicDevices_.push_back(std::move(mem));
    dynamicDevices_.push_back(std::move(port));

    char memLabel[64], portLabel[64];
    std::snprintf(memLabel,  sizeof(memLabel),  "BankedRAM $%04X–$%04X (%d banks)",
                  primaryStart, primaryEnd, numBanks);
    std::snprintf(portLabel, sizeof(portLabel), "BankSelect $%04X", bankSelectAddr);

    bus_.addDevice(primaryStart,   primaryEnd,    memPtr,  memLabel);
    bus_.addDevice(bankSelectAddr, bankSelectAddr, portPtr, portLabel);
    return memPtr;
}

SwitchableRegion* Machine::mountSwitchableRegion(uint16_t start, uint16_t end,
                                                  const std::string& label) {
    auto reg = std::make_unique<SwitchableRegion>(label);
    SwitchableRegion* ptr = reg.get();
    dynamicDevices_.push_back(std::move(reg));
    bus_.addDevice(start, end, ptr, label);
    return ptr;
}

void Machine::addRegionOption(SwitchableRegion* region, IBusDevice* dev,
                               const std::string& optionLabel) {
    region->addOption(dev, optionLabel);
}

BankController* Machine::mountBankController(uint16_t addr, const std::string& label) {
    auto ctrl = std::make_unique<BankController>(label);
    BankController* ptr = ctrl.get();
    dynamicDevices_.push_back(std::move(ctrl));
    bus_.addDevice(addr, addr, ptr, label);
    return ptr;
}

void Machine::addControllerMapping(BankController* ctrl, uint8_t value,
                                    SwitchableRegion* region, uint8_t bankIndex) {
    ctrl->addMapping(value, region, bankIndex);
}

void Machine::unmountAt(size_t busIndex) {
    if (busIndex >= bus_.devices().size()) return;
    IBusDevice* dev = bus_.devices()[busIndex].device;
    bus_.removeAt(busIndex);
    if (!dev) return;
    // Free dynamic device only if no other bus entries still reference it
    bool stillMapped = false;
    for (const auto& e : bus_.devices())
        if (e.device == dev) { stillMapped = true; break; }
    if (!stillMapped) {
        auto it = std::find_if(dynamicDevices_.begin(), dynamicDevices_.end(),
            [dev](const auto& p) { return p.get() == dev; });
        if (it != dynamicDevices_.end()) {
            // A preset's chips keep pointers to its ROMs and banked regions,
            // so there the object stays until the machine is rebuilt.
            if (!hasPreset_) dynamicDevices_.erase(it);
        } else {
            // A built-in chip is no longer clocked once removed. Reset it, or
            // an interrupt or a held CPU would stay that way for ever.
            dev->reset();
        }

        // Also remove from fixed-device panel list so it doesn't appear
        // as a "contained device" after being explicitly removed.
        auto fit = std::find(activeFixedDevices_.begin(), activeFixedDevices_.end(), dev);
        if (fit != activeFixedDevices_.end())
            activeFixedDevices_.erase(fit);
    }
}

void Machine::keyEvent(int sym, bool pressed) { if (keyMapper_) keyMapper_->keyEvent(sym, pressed); }
void Machine::clearKeys()                     { if (keyMapper_) keyMapper_->clearKeys(); }

void Machine::reset() {
    ram_.reset();
    for (IBusDevice* dev : activeFixedDevices_) dev->reset();
    bus_.reset();   // dynamic devices and anything mapped directly
    audio_.clear();
    nmiPrev_ = false;
    activeCpu_->reset();
}

bool Machine::tick() {
    for (IBusDevice* dev : activeFixedDevices_) dev->clock();
    bus_.clock();   // ticks dynamic devices; skips fixed chips above

    if (irqLine_) activeCpu_->setIRQLine(irqLine_());
    if (nmiLine_) {
        const bool level = nmiLine_();
        if (level && !nmiPrev_) activeCpu_->nmi();
        nmiPrev_ = level;
    }
    if (speaker_) audio_.add(speaker_());
    if (vicActive_ && vic_.cpuStalled()) return false;
    if (warpHandler_ && cpu6510_.PC == kLoadSerial && activeCpu_->complete()) runWarpLoad();
    activeCpu_->clock();
    return true;
}

bool Machine::selectCPU(const std::string& name) {
    ICPU* next = nullptr;
    if      (name == cpu6510_.cpuName())  next = &cpu6510_;
    else if (name == cpu6502_.cpuName())  next = &cpu6502_;
    else if (name == cpu8502_.cpuName())  next = &cpu8502_;
    else if (name == cpu65c02_.cpuName()) next = &cpu65c02_;
    else if (name == cpuZ80_.cpuName())   next = &cpuZ80_;
    if (!next) return false;
    activeCpu_ = next;
    activeCpu_->reset();
    return true;
}

void Machine::setCharOutCallback(std::function<void(uint8_t)> cb) {
    bus_.onCharOut = std::move(cb);
}

// ---------------------------------------------------------------------------
// Config helpers
// ---------------------------------------------------------------------------

std::vector<Machine::PanelEntry> Machine::panelDevices() {
    std::vector<PanelEntry> result;
    std::unordered_set<IBusDevice*> onBus;

    // Collect every bus entry that has a panel — no deduplication so that the
    // same chip mapped at two addresses produces two independently-labelled
    // entries (both open the same panel, but the menu is self-describing).
    for (const auto& e : bus_.devices()) {
        auto* panel = dynamic_cast<IHasPanel*>(e.device);
        if (panel) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%s $%04X-$%04X",
                          e.device->deviceName(), e.start, e.end);
            result.push_back({ buf, e.device, panel });
            onBus.insert(e.device);
        }
    }

    // Fixed chips not directly on the bus (e.g. inside C64IOSpace inside a
    // SwitchableRegion).  Walk the bus — including one level into any
    // SwitchableRegion's options — to find the chip and derive its address.
    auto findAddr = [&](IBusDevice* dev) -> std::string {
        auto fmtRange = [](const char* name, uint16_t lo, uint16_t hi) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%s $%04X-$%04X", name, lo, hi);
            return std::string(buf);
        };
        for (const auto& e : bus_.devices()) {
            if (!e.device) continue;
            // Direct container
            auto r = e.device->findSubDevice(dev);
            if (r.valid())
                return fmtRange(dev->deviceName(),
                                static_cast<uint16_t>(e.start + r.start),
                                static_cast<uint16_t>(e.start + r.end));
            // One level deep through SwitchableRegion
            if (auto* sr = dynamic_cast<SwitchableRegion*>(e.device)) {
                for (const auto& opt : sr->options()) {
                    if (!opt.device) continue;
                    r = opt.device->findSubDevice(dev);
                    if (r.valid())
                        return fmtRange(dev->deviceName(),
                                        static_cast<uint16_t>(e.start + r.start),
                                        static_cast<uint16_t>(e.start + r.end));
                }
            }
        }
        return dev->deviceName();  // no address found — just the chip name
    };

    for (IBusDevice* dev : activeFixedDevices_) {
        auto* panel = dynamic_cast<IHasPanel*>(dev);
        if (panel && !onBus.count(dev))
            result.push_back({ findAddr(dev), dev, panel });
    }

    return result;
}

const char* Machine::idForDevice(const IBusDevice* dev) const {
    if (dev == &vic_)        return "vic";
    if (dev == &sid_)        return "sid";
    if (dev == &cia1_)       return "cia1";
    if (dev == &cia2_)       return "cia2";
    if (dev == &ram_)        return "ram";
    if (dev == &ula_)          return "ula";
    if (dev == &appleIIVideo_) return "apple2e_video";
    if (dev == &appleIIIO_)    return "apple2e_io";
    if (dev == &appleIIMemory_) return "apple2_memory";
    if (dev == &diskII_)        return "disk2";
    if (dev == &vic6560_)       return "vic6560";
    if (dev == &petVideo_)      return "pet_video";
    if (dev == &via1_)          return "via1";
    if (dev == &via2_)          return "via2";
    if (dev == &pia1_)          return "pia1";
    if (dev == &pia2_)          return "pia2";
    if (dev == &c64IOSpace_)    return "c64_io_space";
    if (dev == &epyxFastLoad_)  return "epyx_fastload";
    if (dev == nullptr)         return "char_out";
    for (const auto& d : dynamicDevices_) {
        if (d.get() != dev) continue;
        if (dynamic_cast<const ROM*>(dev))              return "rom";
        if (dynamic_cast<const BankedMemory*>(dev))    return "banked_ram";
        if (dynamic_cast<const BankSelectPort*>(dev))  return "bank_select";
        if (dynamic_cast<const SwitchableRegion*>(dev)) return "switchable_region";
        if (dynamic_cast<const BankController*>(dev))  return "bank_controller";
    }
    return "unknown";
}

IBusDevice* Machine::deviceForId(const std::string& id) {
    if (id == "vic")          return &vic_;
    if (id == "sid")          return &sid_;
    if (id == "cia1")         return &cia1_;
    if (id == "cia2")         return &cia2_;
    if (id == "ram")          return &ram_;
    if (id == "ula")           return &ula_;
    if (id == "apple2e_video") return &appleIIVideo_;
    if (id == "apple2e_io")    return &appleIIIO_;
    if (id == "c64_io_space")   return &c64IOSpace_;
    if (id == "epyx_fastload")  return &epyxFastLoad_;
    if (id == "char_out")       return nullptr;
    return nullptr;
}

// ---------------------------------------------------------------------------
// saveConfig
// ---------------------------------------------------------------------------

MachineConfigResult Machine::saveConfig(const std::string& path, int cyclesPerFrame) const {
    using json = nlohmann::json;

    json root;

    // Preset machines serialise as a self-contained definition rather than a
    // raw device list, so that the banking wiring can be fully reconstructed.
    if (hasPreset_) {
        root["version"] = 2;
        root["preset"]  = preset_.name;
        json pc;
        for (const auto& [key, romPath] : preset_.roms) pc[key] = romPath;
        pc["key_matrix_transpose"] = preset_.keyMatrixTranspose;
        root["preset_config"]     = pc;
        if (cyclesPerFrame > 0)
            root["cycles_per_frame"] = cyclesPerFrame;
        // SID revision lives at the root: in preset mode the SID is inside
        // C64IOSpace and so never appears in the device list below.
        root["sid_model"] = sid_.modelName();

        std::ofstream f(path);
        if (!f)
            return { false, "[Config] Error: cannot write to " + path };
        f << root.dump(2);
        return { true, "[Config] Saved: " + path };
    }

    root["version"] = 1;
    root["cpu"]     = activeCpu_->cpuName();
    if (cyclesPerFrame > 0)
        root["cycles_per_frame"] = cyclesPerFrame;
    root["sid_model"] = sid_.modelName();

    json devArray = json::array();
    for (const auto& e : bus_.devices()) {
        json entry;
        entry["id"]    = idForDevice(e.device);
        entry["label"] = e.label;

        std::ostringstream ss;
        ss << std::uppercase << std::hex << std::setfill('0');
        ss << std::setw(4) << e.start;
        entry["start"] = ss.str();
        ss.str("");
        ss << std::setw(4) << e.end;
        entry["end"]   = ss.str();

        const std::string devId = idForDevice(e.device);

        // Persist file path for ROM entries so they can be reloaded
        if (devId == "rom") {
            const auto* rom = static_cast<const ROM*>(e.device);
            entry["path"] = rom->filePath();
        }

        // Persist bank count + companion port address for banked_ram entries
        if (devId == "banked_ram") {
            const auto* bm = static_cast<const BankedMemory*>(e.device);
            entry["num_banks"] = bm->numBanks();
            // Find the companion BankSelectPort on the bus
            for (const auto& e2 : bus_.devices()) {
                const auto* bsp = dynamic_cast<const BankSelectPort*>(e2.device);
                if (bsp && bsp->targetMemory() == bm) {
                    entry["bank_select_addr"] = e2.start;
                    break;
                }
            }
        }

        // bank_select entries are reconstructed via banked_ram's bank_select_addr on load.
        if (devId == "bank_select") continue;

        devArray.push_back(entry);
    }
    root["devices"] = devArray;

    std::ofstream f(path);
    if (!f)
        return { false, "[Config] Error: cannot write to " + path };

    f << root.dump(2);
    return { true, "[Config] Saved: " + path };
}

// ---------------------------------------------------------------------------
// loadConfig
// ---------------------------------------------------------------------------

MachineConfigResult Machine::loadConfig(const std::string& path) {
    // A file can be valid JSON and still hold the wrong kind of value anywhere.
    try {
        return loadConfigFile(path);
    } catch (const std::exception& e) {
        if (!hasPreset_) resetAddressMap();      // may have stopped half way
        return { false, "[Config] Error in " + path + ": " + e.what() };
    }
}

MachineConfigResult Machine::loadConfigFile(const std::string& path) {
    using json = nlohmann::json;

    std::ifstream f(path);
    if (!f)
        return { false, "[Config] Error: cannot open " + path };

    json root;
    try {
        root = json::parse(f);
    } catch (const json::exception& e) {
        return { false, std::string("[Config] JSON parse error: ") + e.what() };
    }

    // SID revision applies to both config shapes, so it is restored before the
    // branch below returns.  reset() deliberately preserves the model, so the
    // preset builders further down will not clobber it.
    sid_.setModelByName(root.value("sid_model", "6581"));

    // Version 2: preset block — reconstruct via the appropriate builder.
    if (root.contains("preset")) {
        const std::string preset = root["preset"].get<std::string>();
        const json pc = root.value("preset_config", json::object());
        RomPaths roms;
        for (const auto& [key, value] : pc.items())
            if (value.is_string()) roms[key] = value.get<std::string>();
        // Files written before v0.36 stored single-ROM machines under "kernal".
        if (!roms.count("rom") && roms.count("kernal")) roms["rom"] = roms["kernal"];
        const bool xpose = pc.value("key_matrix_transpose", false);

        auto result = buildPreset(preset, roms, xpose);
        if (!result.ok) return result;
        result.message            = "[Config] Loaded: " + path + "  (" + result.message + ")";
        result.hasPreset          = true;
        result.presetType         = preset;
        result.keyMatrixTranspose = xpose;
        result.cyclesPerFrame     = root.value("cycles_per_frame", 0);
        return result;
    }

    if (!root.contains("devices") || !root["devices"].is_array())
        return { false, "[Config] Error: missing 'devices' array" };

    // Start from the default machine's wiring so nothing of a previous preset
    // is left, then replace its address map with the one in the file.
    resetAddressMap();
    bus_.clearDevices();

    for (const auto& entry : root["devices"]) {
        const std::string id    = entry.value("id",    "");
        const std::string label = entry.value("label", "");
        const std::string sStr  = entry.value("start", "0000");
        const std::string eStr  = entry.value("end",   "0000");

        const uint16_t start = static_cast<uint16_t>(std::stoul(sStr, nullptr, 16));
        const uint16_t end   = static_cast<uint16_t>(std::stoul(eStr, nullptr, 16));

        if (id == "rom") {
            const std::string filePath = entry.value("path", "");
            if (!filePath.empty())
                mountROM(start, end, label, filePath);
        } else if (id == "banked_ram") {
            const uint8_t  numBanks      = static_cast<uint8_t>(entry.value("num_banks", 4));
            const uint16_t bankSelectAddr = static_cast<uint16_t>(
                entry.value("bank_select_addr", 0xDFFF));
            mountBankedMemory(start, end, bankSelectAddr, numBanks);
        } else {
            IBusDevice* dev = deviceForId(id);
            if (id != "unknown")
                bus_.addDevice(start, end, dev, label);
        }
    }

    const std::string cpuName = root.value("cpu", "");
    if (!cpuName.empty()) selectCPU(cpuName);
    MachineConfigResult result;
    result.ok             = true;
    result.message        = "[Config] Loaded: " + path + "  (CPU: " + activeCpu_->cpuName() + ")";
    result.cyclesPerFrame = root.value("cycles_per_frame", 0);
    return result;
}
