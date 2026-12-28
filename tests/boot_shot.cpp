// Headless harness: builds a preset, runs it, optionally loads media and types
// text, and writes the picture as a PPM.
//
//   boot_shot <preset> <seconds> <out.ppm> <key=rom>...
//       [--disk image] [--warp] [--prg file] [--type "TEXT"] [--then seconds]
//
// In TEXT, \n is Return. --disk goes to the 1541 on a C64 and to the Disk II
// on an Apple. --prg is injected after the boot time has passed.
#include "emulator/core/Machine.h"
#include "emulator/devices/Drive1541.h"
#include <SDL.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

int main(int argc, char** argv) {
    if (argc < 4) { std::fprintf(stderr, "usage: boot_shot preset secs out.ppm key=rom...\n"); return 2; }
    const std::string preset = argv[1];
    const double secs = std::atof(argv[2]);
    double then = 1.0;
    Machine::RomPaths roms;
    std::string text, disk, prg;
    bool warp = false;
    for (int i = 4; i < argc; ++i) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if      (a == "--type" && more) text = argv[++i];
        else if (a == "--disk" && more) disk = argv[++i];
        else if (a == "--prg"  && more) prg  = argv[++i];
        else if (a == "--then" && more) then = std::atof(argv[++i]);
        else if (a == "--warp") warp = true;
        else if (const auto eq = a.find('='); eq != std::string::npos) roms[a.substr(0, eq)] = a.substr(eq + 1);
    }
    static Machine m;
    static Drive1541 drive(8);
    if (preset != "default") {
        const auto r = m.buildPreset(preset, roms);
        if (!r.ok) { std::fprintf(stderr, "build failed: %s\n", r.message.c_str()); return 1; }
    }
    const bool c64 = preset == "c64";
    if (c64) m.cia2().connectIEC(&drive);
    if (!disk.empty()) {
        IPeripheral& p = c64 ? static_cast<IPeripheral&>(drive) : m.diskII();
        if (!p.mount(disk)) { std::fprintf(stderr, "mount failed: %s\n", p.mountError().c_str()); return 1; }
    }
    m.reset();
    if (warp) m.enableWarpLoad([] { return drive.warpLoadInto(m.ram()); });

    const double gap = preset == "spectrum48" ? 0.12 : 0.05;
    long long total = 0;
    auto run = [&](double s) {
        for (long long n = (long long)(s * m.clockHz()); n > 0; --n, ++total)
            if (m.tick() && c64) { drive.clock(); m.cia2().updateIECInputBits(); }
    };
    const auto t0 = std::chrono::steady_clock::now();
    run(secs);
    if (!prg.empty()) {
        std::ifstream f(prg, std::ios::binary);
        const std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), {});
        std::printf("%s\n", m.injectPrg(data).message.c_str());
        run(1.0);
    }
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        int sym = c; bool shift = false;
        static const char* const tbl = "!1@2#3$4%5^6&7*8(9)0_-+=:;\"'<,>.?/";
        if (c == '\\' && i + 1 < text.size() && text[i + 1] == 'n') { sym = SDLK_RETURN; ++i; }
        else if (c >= 'A' && c <= 'Z') sym = c + 32;
        else if (const char* p = std::strchr(tbl, c); p && ((p - tbl) & 1) == 0) { shift = true; sym = p[1]; }
        if (shift) m.keyEvent(SDLK_LSHIFT, true);
        m.keyEvent(sym, true);  run(gap);
        m.keyEvent(sym, false);
        if (shift) m.keyEvent(SDLK_LSHIFT, false);
        run(gap);
    }
    run(then);
    const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const auto s = m.screenInfo();
    FILE* f = std::fopen(argv[3], "wb");
    if (!f) { std::perror(argv[3]); return 1; }
    std::fprintf(f, "P6\n%d %d\n255\n", s.width, s.height);
    for (int i = 0; i < s.width * s.height; ++i) std::fwrite(s.pixels + i * 4, 1, 3, f);
    std::fclose(f);
    std::printf("%s\n%.1fx real time\n", m.cpu().stateString().c_str(), total / m.clockHz() / wall);
}
