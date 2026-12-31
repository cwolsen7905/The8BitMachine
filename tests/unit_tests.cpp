// Unit tests for the emulator core. No ROM images are needed: machines are
// built from tiny ROMs written to a temporary folder.
#include "emulator/core/Machine.h"
#include "emulator/cpu/Disassembler.h"
#include "emulator/devices/Drive1541.h"
#include "emulator/devices/MatrixKeyMapper.h"
#include <SDL.h>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

static int g_failed = 0, g_checks = 0;
#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failed; \
    std::printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { ++g_checks; const long long x = (long long)(a), y = (long long)(b); if (x != y) { ++g_failed; \
    std::printf("  FAIL %s:%d  %s = $%llX, expected $%llX\n", __FILE__, __LINE__, #a, x, y); } } while (0)

using Bytes = std::vector<uint8_t>;
namespace fs = std::filesystem;
static fs::path g_dir;

static std::string romFile(const std::string& name, const Bytes& data) {
    const fs::path p = g_dir / name;
    std::ofstream(p, std::ios::binary).write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
    return p.string();
}

// ---------------------------------------------------------------------------
// A 6502-family CPU on flat RAM
// ---------------------------------------------------------------------------
template <class Cpu> struct Rig {
    Memory ram; Bus bus; Cpu cpu;
    explicit Rig(const Bytes& code) {
        bus.addDevice(0, 0xFFFF, &ram, "RAM");
        cpu.connectBus(&bus);
        for (size_t i = 0; i < code.size(); ++i) ram.write(uint16_t(0x0200 + i), code[i]);
        cpu.reset(); finish();
    }
    void finish() { while (!cpu.complete()) cpu.clock(); }
    void step(int n = 1) { while (n--) { cpu.clock(); finish(); } }
};

static void testInterrupts() {
    // An IRQ raised while masked must still be taken after CLI, one
    // instruction later.
    Rig<CPU6502> r({ 0xEA, 0x58, 0xEA, 0xEA });              // NOP CLI NOP NOP
    r.ram.write(0xFFFE, 0x00); r.ram.write(0xFFFF, 0x30);
    r.cpu.setIRQLine(true);
    r.step(2);
    CHECK_EQ(r.cpu.PC, 0x0202);
    r.step();  CHECK_EQ(r.cpu.PC, 0x0203);                   // the instruction after CLI runs
    r.step();  CHECK_EQ(r.cpu.PC, 0x3000);

    // BRK then RTI restores the interrupt mask as it was.
    Rig<CPU6502> b({ 0x58, 0x00, 0xEA });
    b.ram.write(0xFFFE, 0x00); b.ram.write(0xFFFF, 0x30); b.ram.write(0x3000, 0x40);
    b.step(2);
    CHECK_EQ(b.cpu.PC, 0x3000);
    CHECK(b.cpu.P & CPU6502Base::I);
    b.step();
    CHECK_EQ(b.cpu.PC, 0x0203);
    CHECK(!(b.cpu.P & CPU6502Base::I));

    // The CMOS part leaves decimal mode on an interrupt; the NMOS does not.
    Rig<CPU65C02> c({ 0xF8, 0x00 }); c.step(2); CHECK(!(c.cpu.P & CPU6502Base::D));
    Rig<CPU6502>  n({ 0xF8, 0x00 }); n.step(2); CHECK(n.cpu.P & CPU6502Base::D);
}

static void testUndocumentedOpcodes() {
    Rig<CPU6502> r({ 0xA7, 0x10,        // LAX $10
                     0x87, 0x11,        // SAX $11
                     0xC7, 0x10,        // DCP $10
                     0x07, 0x12,        // SLO $12
                     0x04, 0x10,        // NOP $10
                     0x1C, 0x00, 0x10,  // NOP $1000,X
                     0xEA });
    r.ram.write(0x10, 0x5A); r.ram.write(0x12, 0x81);
    r.step(); CHECK_EQ(r.cpu.A, 0x5A); CHECK_EQ(r.cpu.X, 0x5A);
    r.step(); CHECK_EQ(r.ram.read(0x11), 0x5A);
    r.step(); CHECK_EQ(r.ram.read(0x10), 0x59); CHECK(r.cpu.P & CPU6502Base::C);
    r.step(); CHECK_EQ(r.ram.read(0x12), 0x02); CHECK_EQ(r.cpu.A, 0x5A); CHECK(r.cpu.P & CPU6502Base::C);
    r.step(2); CHECK_EQ(r.cpu.PC, 0x020D);

    // The disassembler and the CPU must agree about every instruction's size.
    for (int cmos = 0; cmos < 2; ++cmos)
        for (int op = 0; op < 256; ++op) {
            auto size = [&](auto cpu) {
                Memory ram; Bus bus; bus.addDevice(0, 0xFFFF, &ram, "RAM");
                cpu.connectBus(&bus);
                ram.write(0x0200, uint8_t(op)); ram.write(0x0201, 0); ram.write(0x0202, 0);
                cpu.reset(); while (!cpu.complete()) cpu.clock();
                cpu.clock();
                const auto line = Disassembler::disassemble(bus, 0x0200, 1, cmos != 0);
                CHECK(line[0].mnemonic[0] != '?');
                const std::string m = line[0].mnemonic;
                if (m == "JMP" || m == "JSR" || m == "RTS" || m == "RTI" || m == "BRK" || m == "JAM") return;
                if (cpu.PC != 0x0200 + line[0].byteCount) std::printf("    opcode $%02X %s\n", op, m.c_str());
                CHECK_EQ(cpu.PC, 0x0200 + line[0].byteCount);
            };
            if (cmos) size(CPU65C02{}); else size(CPU6502{});
        }
}

// ---------------------------------------------------------------------------
// Bus
// ---------------------------------------------------------------------------
static void testBus() {
    Memory ram; Bus bus;
    int out = -1;
    bus.onCharOut = [&](uint8_t c) { out = c; };
    bus.addDevice(0x0000, 0xFFFF, &ram, "RAM");
    bus.write(0xF000, 0x42);                                 // no CHAR_OUT here: ordinary RAM
    CHECK_EQ(bus.read(0xF000), 0x42); CHECK_EQ(out, -1);
    bus.clearDevices();
    bus.addDevice(0xF000, 0xF000, nullptr, "CHAR_OUT");
    bus.addDevice(0x0000, 0xFFFF, &ram, "RAM");
    bus.write(0xF000, 'A');
    CHECK_EQ(out, 'A'); CHECK_EQ(bus.read(0xF000), 0xFF);
}

// ---------------------------------------------------------------------------
// C64, with a KERNAL that just loops
// ---------------------------------------------------------------------------
static Machine::RomPaths c64Roms() {
    Bytes kernal(0x2000, 0xEA), basic(0x2000, 0xBA), chars(0x1000, 0x00);
    kernal[0] = 0x4C; kernal[1] = 0x00; kernal[2] = 0xE0;    // $E000: JMP $E000
    kernal[0x1FFC] = 0x00; kernal[0x1FFD] = 0xE0;
    kernal[0x1FFE] = 0x00; kernal[0x1FFF] = 0xE0;
    for (int i = 0; i < 8; ++i) chars[8 + i] = 0xFF;         // character 1 is a solid block
    return { { "kernal", romFile("k.bin", kernal) }, { "basic", romFile("b.bin", basic) }, { "char", romFile("c.bin", chars) } };
}
static void run(Machine& m, long n) { while (n--) m.tick(); }

static void testC64Memory() {
    auto m = std::make_unique<Machine>();
    CHECK(m->buildPreset("c64", c64Roms()).ok);
    Bus& bus = m->bus();
    CHECK_EQ(bus.read(0xA000), 0xBA);
    CHECK_EQ(bus.read(0xD011) & 0x10, 0);                    // blank until the KERNAL turns the picture on
    CHECK(std::make_unique<Machine>()->bus().read(0xD011) & 0x10);   // a custom machine shows one at once
    bus.write(0xA000, 0x11); bus.write(0xE000, 0x22); bus.write(0x8000, 0x33); bus.write(0xF533, 0x44);
    CHECK_EQ(bus.read(0xA000), 0xBA);                        // ROM still showing
    CHECK_EQ(bus.read(0x8000), 0x33);                        // empty cartridge slot is RAM
    CHECK_EQ(m->ram().read(0xA000), 0x11);
    CHECK_EQ(m->ram().read(0xE000), 0x22);
    CHECK_EQ(m->ram().read(0xF533), 0x44);
    CHECK_EQ(m->ram().read(0x0000), 0x00);                   // not aliased to the window's offset

    // A missing or wrong-sized ROM leaves the running machine alone.
    auto bad = c64Roms(); bad["basic"] = bad["char"];
    CHECK(!m->buildPreset("c64", bad).ok);
    CHECK_EQ(m->presetType() == "c64", true);
    CHECK_EQ(bus.read(0xA000), 0xBA);
}

static void testCia() {
    CIA6526 cia; cia.reset();
    cia.write(0x04, 3); cia.write(0x05, 0); cia.write(0x0E, 0x11);   // timer A, 3 cycles
    for (int i = 0; i < 10; ++i) cia.clock();
    CHECK(!cia.irqAsserted());                               // pending but masked
    cia.write(0x0D, 0x81);
    CHECK(cia.irqAsserted());                                // unmasking raises it
    CHECK_EQ(cia.peek(0x0D) & 0x81, 0x81);
    CHECK(cia.irqAsserted());                                // looking does not acknowledge
    cia.read(0x0D);
    CHECK(!cia.irqAsserted());

    cia.write(0x02, 0x00); cia.write(0x00, 0x00);
    CHECK_EQ(cia.read(0x00), 0xFF);                          // inputs float high
    cia.write(0x02, 0xFF); cia.write(0x00, 0xFD);            // scan column 1
    cia.setKey(1, 0, true);
    CHECK_EQ(cia.read(0x01), 0xFE);
    cia.setJoystickB(0xEF);
    CHECK_EQ(cia.read(0x01), 0xEE);
}

static uint32_t pixel(const Machine& m, int x, int y) {
    const auto s = m.screenInfo();
    const uint8_t* p = s.pixels + (y * s.width + x) * 4;
    return uint32_t(p[0]) << 16 | uint32_t(p[1]) << 8 | p[2];
}

static void testVicII() {
    auto m = std::make_unique<Machine>();
    CHECK(m->buildPreset("c64", c64Roms()).ok);
    Bus& bus = m->bus();
    const int X0 = VIC6566::BORDER_X, Y0 = VIC6566::BORDER_Y;
    constexpr uint32_t kBlack = 0x000000, kWhite = 0xFFFFFF, kRed = 0x883932, kGreen = 0x55A049;
    bus.write(0xD020, 0); bus.write(0xD021, 0); bus.write(0xD011, 0x1B); bus.write(0xD016, 0x08); bus.write(0xD018, 0x14);
    bus.write(0x0400, 1); bus.write(0xD800, 1);              // solid block, top left, white
    run(*m, 40000);
    CHECK_EQ(pixel(*m, X0, Y0), kWhite);                     // the first cell starts exactly at
    CHECK_EQ(pixel(*m, X0 + 7, Y0 + 7), kWhite);             // the corner of the window
    CHECK_EQ(pixel(*m, X0 + 8, Y0), kBlack);
    CHECK_EQ(pixel(*m, X0, Y0 + 8), kBlack);
    CHECK_EQ(pixel(*m, X0 - 1, Y0), kBlack);

    // A sprite over that block: position, collision, priority.
    for (int i = 0; i < 63; ++i) bus.write(uint16_t(0x2000 + i), 0xFF);
    bus.write(0x07F8, 0x80); bus.write(0x07F9, 0x80);
    bus.write(0xD000, 24); bus.write(0xD001, 50); bus.write(0xD027, 2); bus.write(0xD015, 1);
    run(*m, 40000);
    CHECK_EQ(pixel(*m, X0, Y0), kRed);
    CHECK_EQ(pixel(*m, X0 + 23, Y0 + 20), kRed);
    CHECK_EQ(pixel(*m, X0 + 24, Y0), kBlack);
    CHECK_EQ(pixel(*m, X0, Y0 + 21), kBlack);
    CHECK_EQ(bus.read(0xD01F), 1);                           // sprite 0 touched the text
    CHECK_EQ(bus.read(0xD01F), 0);                           // and reading cleared it
    bus.write(0xD01B, 1); run(*m, 40000);
    CHECK_EQ(pixel(*m, X0, Y0), kWhite);                     // behind the text
    CHECK_EQ(pixel(*m, X0 + 8, Y0), kRed);
    CHECK_EQ(bus.read(0xD01E), 0);
    bus.write(0xD002, 40); bus.write(0xD003, 50); bus.write(0xD028, 5); bus.write(0xD015, 3);
    run(*m, 40000);
    CHECK_EQ(bus.read(0xD01E), 3);                           // sprites 0 and 1 overlap
    CHECK_EQ(pixel(*m, X0 + 16, Y0), kRed);                  // the lower number is in front
    CHECK_EQ(pixel(*m, X0 + 24, Y0), kGreen);

    // Raster interrupt: stays up until acknowledged.
    bus.write(0xD015, 0); bus.write(0xD012, 100); bus.write(0xD019, 0x0F); bus.write(0xD01A, 1);
    CHECK(!m->vic().irqAsserted());
    run(*m, 20000);
    CHECK(m->vic().irqAsserted());
    bus.read(0xD019); CHECK(m->vic().irqAsserted());
    bus.write(0xD019, 1); CHECK(!m->vic().irqAsserted());

    // Bad lines: 25 a frame, 40-odd stolen cycles each.
    long held = 0;
    for (int i = 0; i < 65 * 263; ++i) held += !m->tick();
    CHECK(held > 25 * 40 && held < 25 * 45);
}

static void testKeyboard() {
    auto m = std::make_unique<Machine>();
    CHECK(m->buildPreset("c64", c64Roms()).ok);
    Bus& bus = m->bus();
    bus.write(0xDC02, 0xFF); bus.write(0xDC03, 0x00);
    auto down = [&](int col, int row) { bus.write(0xDC00, uint8_t(~(1 << col))); return !(bus.read(0xDC01) & (1 << row)); };
    // Shift + ' on the host is a double quote: Shift + 2 on a C64.
    m->keyEvent(SDLK_LSHIFT, true); m->keyEvent(SDLK_QUOTE, true);
    CHECK(down(7, 3)); CHECK(down(1, 7));
    m->keyEvent(SDLK_QUOTE, false); m->keyEvent(SDLK_LSHIFT, false);
    CHECK(!down(7, 3)); CHECK(!down(1, 7));
    // Shift + 2 is @, which has its own unshifted key.
    m->keyEvent(SDLK_LSHIFT, true); m->keyEvent(SDLK_2, true);
    CHECK(down(5, 6)); CHECK(!down(1, 7));
    // Letting go of Shift first must still release the key.
    m->keyEvent(SDLK_LSHIFT, false); m->keyEvent(SDLK_2, false);
    CHECK(!down(5, 6));
    m->keyEvent(SDLK_UP, true); CHECK(down(0, 7)); CHECK(down(1, 7)); m->keyEvent(SDLK_UP, false);

    // Every grid can type every character its BASIC needs.
    struct { const char* name; const MatrixKeyMapper::Grid& grid; } grids[] = {
        { "c64", MatrixKeyMapper::c64() }, { "vic20", MatrixKeyMapper::vic20() },
        { "pet", MatrixKeyMapper::pet() }, { "spectrum", MatrixKeyMapper::spectrum() } };
    for (auto& g : grids) {
        int pressed = 0;
        MatrixKeyMapper map(g.grid, [&](int, int, bool d) { pressed += d; }, [] {});
        for (const char* c = "abcdefghijklmnopqrstuvwxyz0123456789 ,./;-="; *c; ++c) {
            pressed = 0; map.keyEvent(*c, true); map.keyEvent(*c, false);
            if (!pressed) std::printf("    %s cannot type %c\n", g.name, *c);
            CHECK(pressed > 0);
        }
        map.keyEvent(SDLK_LSHIFT, true);
        for (const char* c = "1345890';,./="; *c; ++c) {     // ! # $ % * ( ) " : < > ? +
            pressed = 0; map.keyEvent(*c, true); map.keyEvent(*c, false);
            if (pressed < 1) std::printf("    %s cannot type shift %c\n", g.name, *c);
            CHECK(pressed >= 1);
        }
    }
}

// ---------------------------------------------------------------------------
// VIA
// ---------------------------------------------------------------------------
static void testVia() {
    VIA6522 via;
    via.write(0xE, 0xC0); via.write(0xB, 0x40);              // T1 interrupt, free running
    via.write(0x4, 10); via.write(0x5, 0);
    int first = 0; while (!via.irqAsserted() && first < 100) { via.clock(); ++first; }
    CHECK(first >= 10 && first <= 12);
    via.peek(0x4); CHECK(via.irqAsserted());
    via.read(0x4); CHECK(!via.irqAsserted());
    int again = 0; while (!via.irqAsserted() && again < 100) { via.clock(); ++again; }
    CHECK_EQ(again, 12);                                     // latch + 2
}

// ---------------------------------------------------------------------------
// Apple II
// ---------------------------------------------------------------------------
static void testApple() {
    Bytes rom(0x8000, 0x60);
    rom[0x7FFC] = 0x00; rom[0x7FFD] = 0xFF;                  // reset to $FF00: JMP $FF00
    rom[0x7F00] = 0x4C; rom[0x7F01] = 0x00; rom[0x7F02] = 0xFF;
    rom[0x5000] = 0xD0;                                      // $D000 in ROM
    rom[0x0600] = 0x66; rom[0x4600] = 0x46;                  // slot and internal $C600
    auto m = std::make_unique<Machine>();
    CHECK(m->buildPreset("apple2e", { { "rom", romFile("a.rom", rom) } }).ok);
    Bus& bus = m->bus();
    CHECK_EQ(bus.read(0xC061) & 0x80, 0);                    // buttons up: no self-test at boot
    CHECK_EQ(bus.read(0xC600), 0xFF);                        // empty drive stays hidden
    bus.write(0xC007, 0); CHECK_EQ(bus.read(0xC600), 0x46); bus.write(0xC006, 0);

    // Language card: two reads unlock it, and it has two $D000 banks.
    CHECK_EQ(bus.read(0xD000), 0xD0);
    bus.read(0xC083); bus.write(0xD000, 1); bus.read(0xC083);
    bus.write(0xD000, 0x22); CHECK_EQ(bus.read(0xD000), 0x22);
    bus.read(0xC08B); bus.read(0xC08B); bus.write(0xD000, 0x11);
    CHECK_EQ(bus.read(0xD000), 0x11);
    bus.read(0xC083); CHECK_EQ(bus.read(0xD000), 0x22);
    CHECK(bus.read(0xC011) & 0x80);
    bus.read(0xC082); CHECK_EQ(bus.read(0xD000), 0xD0);

    // Auxiliary RAM.
    bus.write(0x1000, 0xAA); bus.write(0xC005, 0); bus.write(0x1000, 0xBB); bus.write(0xC004, 0);
    CHECK_EQ(bus.read(0x1000), 0xAA);
    bus.write(0xC003, 0); CHECK_EQ(bus.read(0x1000), 0xBB); bus.write(0xC002, 0);

    // Hi-res reaches the bottom of the screen; text shows inverse capitals.
    bus.read(0xC050); bus.read(0xC057); bus.read(0xC052);
    const uint16_t last = uint16_t(0x2000 + (191 >> 6) * 40 + ((191 >> 3) & 7) * 128 + (191 & 7) * 1024);
    bus.write(last, 0x7F);
    run(*m, 20000);
    CHECK_EQ(pixel(*m, 4, 191), 0xFFFFFF); CHECK_EQ(pixel(*m, 4, 190), 0);
    bus.read(0xC051);
    bus.write(0x0400, 0x01);                                 // inverse A
    run(*m, 20000);
    int lit = 0; for (int y = 0; y < 8; ++y) for (int x = 0; x < 14; ++x) lit += pixel(*m, x, y) != 0;
    CHECK(lit > 60 && lit < 112);

    // Wrong kind of ROM.
    CHECK(!m->buildPreset("apple2plus", { { "rom", romFile("a.rom", rom) } }).ok);
}

// Read a disk back through the controller the way the boot ROM does.
static void testDiskII() {
    Bytes dsk(143360);
    for (size_t i = 0; i < dsk.size(); ++i) dsk[i] = uint8_t(i * 7 + (i >> 8) * 13);
    DiskII d; d.reset();
    CHECK(d.mount(romFile("t.dsk", dsk)));
    CHECK_EQ(d.peek(0x0C), 0xFF);
    d.read(0x09); d.read(0x0E); d.read(0x0C);
    auto nib = [&] { uint8_t v; do v = d.read(0x0C); while (!(v & 0x80)); return v; };
    auto find = [&](uint8_t third) {
        for (int guard = 0; guard < 20000; ++guard)
            if (nib() == 0xD5 && nib() == 0xAA && nib() == third) return true;
        return false;
    };
    static const char* kValid = "\x96\x97\x9A\x9B\x9D\x9E\x9F\xA6\xA7\xAB\xAC\xAD\xAE\xAF\xB2\xB3\xB4\xB5\xB6\xB7\xB9\xBA\xBB\xBC\xBD\xBE\xBF\xCB\xCD\xCE\xCF\xD3"
                                "\xD6\xD7\xD9\xDA\xDB\xDC\xDD\xDE\xDF\xE5\xE6\xE7\xE9\xEA\xEB\xEC\xED\xEE\xEF\xF2\xF3\xF4\xF5\xF6\xF7\xF9\xFA\xFB\xFC\xFD\xFE\xFF";
    uint8_t dec[256]; std::memset(dec, 0xFF, 256);
    for (int i = 0; i < 64; ++i) dec[uint8_t(kValid[i])] = uint8_t(i);
    static const int kLogical[16] = { 0, 7, 14, 6, 13, 5, 12, 4, 11, 3, 10, 2, 9, 1, 8, 15 };
    int good = 0, tries = 0;
    bool seen[16] = {};
    while (good < 16 && tries++ < 40 && find(0x96)) {
        uint8_t a[4];
        for (auto& v : a) { const uint8_t hi = nib(), lo = nib(); v = uint8_t(((hi << 1) | 1) & lo); }
        CHECK_EQ(a[0] ^ a[1] ^ a[2] ^ a[3], 0);
        const int sec = a[2] & 15;
        if (seen[sec] || !find(0xAD)) continue;
        uint8_t buf[343], x = 0; bool bad = false;
        for (auto& v : buf) { const uint8_t n = dec[nib()]; bad |= n == 0xFF; x ^= n; v = x; }
        CHECK(!bad); CHECK_EQ(buf[342], 0);                  // checksum
        bool same = true;
        for (int i = 0; i < 256; ++i) {
            const int two = (buf[i % 86] >> (2 * (i / 86))) & 3;
            const uint8_t v = uint8_t(buf[86 + i] << 2 | (two & 1) << 1 | two >> 1);
            same &= v == dsk[size_t(kLogical[sec]) * 256 + size_t(i)];
        }
        CHECK(same);
        seen[sec] = true; ++good;
    }
    CHECK_EQ(good, 16);

    // Switched off, the disk turns for about another second, unless it is
    // switched on again. DOS waits a second per sector if it finds it stopped.
    d.read(0x08);
    for (int i = 0; i < 500'000; ++i) d.clock();
    CHECK(d.activity()); CHECK(find(0x96));
    d.read(0x09);
    for (int i = 0; i < 1'500'000; ++i) d.clock();
    CHECK(d.activity());
    d.read(0x08);
    for (int i = 0; i < 1'500'000; ++i) d.clock();
    CHECK(!d.activity());
}

// ---------------------------------------------------------------------------
// Switching machines
// ---------------------------------------------------------------------------
static void testSwitching() {
    auto m = std::make_unique<Machine>();
    Bytes z(0x4000, 0x00); z[0] = 0x18; z[1] = 0xFE;         // JR -2
    const Machine::RomPaths spec = { { "rom", romFile("s.rom", z) } };
    for (int i = 0; i < 3; ++i) {
        CHECK(m->buildPreset("c64", c64Roms()).ok);
        for (int r : { 0x00, 0x01, 0x05, 0x06 }) m->bus().write(uint16_t(0xD400 + r), 0xF0);
        m->bus().write(0xD418, 0x0F); m->bus().write(0xD404, 0x21);
        float a[4096]; double loud = 0;
        m->sid().generateSamples(a, 4096, 44100.0f); m->sid().generateSamples(a, 4096, 44100.0f);
        for (float v : a) loud += v * v;
        CHECK(loud > 0.001);
        run(*m, 5000);
        CHECK(m->buildPreset("spectrum48", spec).ok);
        m->sid().generateSamples(a, 4096, 44100.0f);
        loud = 0; for (float v : a) loud += v * v;
        CHECK(loud < 1e-6);                                  // no note carried over
        run(*m, 5000);
        m->resetAddressMap();
        CHECK(m->selectCPU("MOS 6510"));
        m->bus().write(0x0001, 0x30);                        // used to call into freed memory
        run(*m, 5000);
    }
    // Save and restore a preset.
    CHECK(m->buildPreset("spectrum48", spec).ok);
    const std::string cfg = (g_dir / "cfg.json").string();
    CHECK(m->saveConfig(cfg, 58333).ok);
    auto n = std::make_unique<Machine>();
    const auto r = n->loadConfig(cfg);
    CHECK(r.ok); CHECK(r.presetType == "spectrum48"); CHECK_EQ(r.cyclesPerFrame, 58333);
}

static void removeEntry(Machine& m, uint16_t start) {
    for (size_t i = 0; i < m.bus().devices().size(); ++i)
        if (m.bus().devices()[i].start == start && m.bus().devices()[i].end != 0xFFFF) { m.unmountAt(i); return; }
    CHECK(!"no such entry");
}

static void testRemovingParts() {
    // Remove the VIC while it holds the CPU, with its interrupt on.
    auto m = std::make_unique<Machine>();
    m->bus().write(0xD011, 0x1B); m->bus().write(0xD012, 0x00); m->bus().write(0xD01A, 0x01);
    run(*m, 20000);                                          // past the raster line set above
    bool held = false;
    for (int i = 0; i < 40000 && !held; ++i) held = !m->tick();
    CHECK(held);
    CHECK(m->vic().irqAsserted());
    removeEntry(*m, 0xD000);
    CHECK(m->tick());
    CHECK(!m->vic().irqAsserted());

    // Banked regions of a preset are still referenced by the CPU's port.
    CHECK(m->buildPreset("c64", c64Roms()).ok);
    removeEntry(*m, 0xA000);
    m->bus().write(0x0001, 0x30); m->bus().write(0x0001, 0x37);
    m->reset(); run(*m, 5000);
}

static void testBadConfigs() {
    const char* bad[] = { "[]", "5", "{", "{}", R"({"preset":5})", R"({"sid_model":8580,"devices":[]})", R"({"devices":[5]})",
        R"({"devices":[{"id":"ram","start":"zz","end":"FFFF"}]})", R"({"preset":"c64","preset_config":[]})", R"({"preset":"nope"})" };
    for (const char* text : bad) {
        const std::string j(text);
        auto m = std::make_unique<Machine>();
        CHECK(!m->loadConfig(romFile("bad.json", Bytes(j.begin(), j.end()))).ok);
        CHECK(!m->bus().devices().empty());
        run(*m, 100);
    }
}

int main() {
    g_dir = fs::temp_directory_path() / "t8bm_unit_tests";
    fs::create_directories(g_dir);
    struct { const char* name; void (*fn)(); } tests[] = {
        { "interrupts", testInterrupts }, { "undocumented opcodes", testUndocumentedOpcodes },
        { "bus", testBus }, { "C64 memory", testC64Memory }, { "CIA", testCia }, { "VIC-II", testVicII },
        { "keyboard", testKeyboard }, { "VIA", testVia }, { "Apple II", testApple }, { "Disk II", testDiskII },
        { "switching machines", testSwitching },
        { "removing parts", testRemovingParts }, { "bad configs", testBadConfigs } };
    for (auto& t : tests) {
        const int before = g_failed;
        t.fn();
        std::printf("%s  %s\n", g_failed == before ? "ok  " : "FAIL", t.name);
    }
    fs::remove_all(g_dir);
    std::printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
