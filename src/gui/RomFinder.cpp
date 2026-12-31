#include "gui/RomFinder.h"

#include <chrono>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

namespace romfinder {
namespace {

// One interchangeable group: every key needs one of its listed images.
struct Part { const char* key; std::vector<uint32_t> crcs; };
struct Set  { const char* preset; std::vector<Part> parts; };

// Best choice first; the first complete set for a machine wins.
const std::vector<Set>& knownSets() {
    static const std::vector<Set> sets = {
        { "c64", { { "kernal", { 0xDBE3E7C7, 0xA5C687B3, 0xDCE782FA } },     // 901227-03, -02, -01
                   { "basic",  { 0xF833D117 } },                             // 901226-01
                   { "char",   { 0xEC4272EE } } } },                         // 901225-01
        { "c64", { { "kernal", { 0x70A25C9F } },                             // Open ROMs, generic
                   { "basic",  { 0xDF504549 } },
                   { "char",   { 0xDCF078E5, 0xEC4272EE } } } },
        { "vic20", { { "kernal", { 0xE5E7C174, 0x4BE07CB4 } },               // 901486-06 NTSC, -07 PAL
                     { "basic",  { 0xDB4C43C1 } },                           // 901486-01
                     { "char",   { 0x83E032A6, 0xFCFD8A4B } } } },           // 901460-03, -02
        { "pet", { { "kernal", { 0xCC5298A1 } },                             // BASIC 4, 40 columns
                   { "basic",  { 0x2A940F0A } },
                   { "edit",   { 0x5F85BDF8, 0x3370E359 } },
                   { "char",   { 0xD8408674 } } } },
        { "pet", { { "kernal", { 0xF02238E2 } },                             // BASIC 2
                   { "basic",  { 0xCF35E68B } },
                   { "edit",   { 0xE459AB32 } },
                   { "char",   { 0xD8408674 } } } },
        { "spectrum48", { { "rom", { 0xDDEE531F } } } },
        { "apple2e",    { { "rom", { 0x65989942, 0xE12BE18D } } } },         // enhanced, original
        { "apple2plus", { { "rom", { 0xABEBFA09, 0xF66F9C26 } } } },         // with, without Disk II ROM
    };
    return sets;
}

uint32_t crc32(const std::vector<uint8_t>& data) {
    uint32_t c = 0xFFFFFFFFu;
    for (uint8_t b : data) {
        c ^= b;
        for (int i = 0; i < 8; ++i) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

bool plausibleSize(uintmax_t n) {
    for (uintmax_t s : { 2048, 4096, 8192, 12288, 16384, 20480, 32768 }) if (n == s) return true;
    return false;
}

} // namespace

Result scan(const std::string& folder) {
    namespace fs = std::filesystem;
    using Clock = std::chrono::steady_clock;
    Result result;
    std::unordered_map<uint32_t, std::string> found;
    const auto deadline = Clock::now() + std::chrono::seconds(4);

    std::error_code ec;
    fs::recursive_directory_iterator it(fs::u8path(folder), fs::directory_options::skip_permission_denied, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        if (Clock::now() > deadline) { result.stoppedEarly = true; break; }
        std::error_code fe;
        if (it.depth() > 8) it.disable_recursion_pending();
        if (!it->is_regular_file(fe) || fe || !plausibleSize(it->file_size(fe)) || fe) continue;
        std::ifstream f(it->path(), std::ios::binary);
        const std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), {});
        ++result.filesChecked;
        // Windows throws for a name its code page can't express: skip that file.
        try { found.try_emplace(crc32(data), it->path().string()); } catch (const std::exception&) {}
    }

    for (const auto& set : knownSets()) {
        if (result.sets.count(set.preset)) continue;
        std::unordered_map<std::string, std::string> roms;
        for (const auto& part : set.parts)
            for (uint32_t crc : part.crcs)
                if (auto hit = found.find(crc); hit != found.end()) { roms[part.key] = hit->second; break; }
        if (roms.size() == set.parts.size()) result.sets[set.preset] = std::move(roms);
    }
    return result;
}

} // namespace romfinder
