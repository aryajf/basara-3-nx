// Sengoku Basara 3 Utage (S3HJ08): low memory as the apploader leaves it, and
// the game's own console output in the log (run 1, docs/STATUS.md).
#include "memory.h"

#include <cstdint>
#include <iostream>
#include <string>

void Basara3PrepareNand();     // basara3_nand.cpp
void Basara3CheckLeanMemory();  // basara3_lean.cpp

// Called after the data sections are loaded and before any guest code runs.
extern "C" void WiinxAfterDataSections() {
    // The IOS the disc was built for. OSInit (0x805B92B0, SDK Aug 2010) stops
    // with "This firmware is an improper version for this SDK" unless the
    // running IOS (0x80003140) matches it.
    if (Memory::Read32(0x80003188u) == 0) {
        Memory::Write32(0x80003188u, Memory::Read32(0x80003140u));
    }

    // The toolkit assumes the linker's 64 KiB stack after .bss. This game's is
    // 192 KiB (bss ends at 0x809C25D0, __init_registers sets r1 = 0x809F25D0),
    // so the default arena (0x809D25E0) started inside the stack and OSInit's
    // ClearArena wiped the frames in use. 0x809F25E0 is the value OSInit itself
    // picks on a retail console (0x805B9070).
    constexpr uint32_t kArenaLo = 0x809F25E0u;
    Memory::Write32(0x80000030u, kArenaLo);
    Memory::Write32(0x8000310Cu, kArenaLo);

    std::cerr << "[basara3] boot memory: IOS wanted 0x" << std::hex << Memory::Read32(0x80003188u)
              << " running 0x" << Memory::Read32(0x80003140u) << ", MEM1 arena lo 0x"
              << Memory::Read32(0x8000310Cu) << std::dec << std::endl;

    Basara3CheckLeanMemory();
    Basara3PrepareNand();
}

// Text the game writes to its console (OSReport, OSPanic, printf), one log line
// per guest line. Capped: a message repeated every frame must not fill the card.
extern "C" void WiinxGuestConsoleWrite(const uint8_t* data, uint32_t length) {
    static std::string line;
    static uint32_t written = 0;
    constexpr uint32_t kLimit = 256u * 1024u;
    if (written >= kLimit) return;
    for (uint32_t i = 0; i < length; ++i) {
        const char c = static_cast<char>(data[i]);
        if (c != '\n' && line.size() < 512) {
            if (c != '\r' && c != '\0') line.push_back(c);
            continue;
        }
        std::cerr << "[guest] " << line << std::endl;
        written += static_cast<uint32_t>(line.size()) + 9u;
        line.clear();
        if (c != '\n') line.push_back(c);
    }
    if (written >= kLimit) std::cerr << "[guest] (log limit reached)" << std::endl;
}
