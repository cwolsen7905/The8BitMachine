#pragma once

#include <string>
#include <unordered_map>

// ---------------------------------------------------------------------------
// RomFinder — looks through a folder for ROM images the bundled machines can
// use. Files are recognised by content (CRC-32), so their names don't matter.
//
// Sets that must match, such as a PET's BASIC, editor and KERNAL, are only
// reported when every part is there.
// ---------------------------------------------------------------------------
namespace romfinder {

struct Result {
    // preset type -> (ROM key -> path), complete sets only
    std::unordered_map<std::string, std::unordered_map<std::string, std::string>> sets;
    int  filesChecked = 0;
    bool stoppedEarly = false;    // hit the time limit on a very large folder
};

Result scan(const std::string& folder);

} // namespace romfinder
