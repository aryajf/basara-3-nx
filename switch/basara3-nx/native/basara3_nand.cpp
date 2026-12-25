// Sengoku Basara 3 Utage (S3HJ08): the NAND folders IOS has ready before a disc
// game starts (run 3, docs/STATUS.md). On a console ES makes the title's data
// folder when it launches the disc and IOS leaves an empty /tmp at every boot.
// The managed NAND on the SD card had neither: the game's free-space check
// (0x807ED948) asks ISFS_GetUsage for /tmp and its home folder, got ENOENT, and
// gave up on the save before creating any file.
#include "abi_bridge.h"
#include "hle_stubs.h"
#include "memory.h"
#include "nand_path.h"

#include "basara3_frontend.inc"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <system_error>
#include <vector>

void SwitchBootLogExternal(const char* text) noexcept;  // (app/main.cpp) boot.log

namespace {

namespace fs = std::filesystem;

// Everything inside `directory`, not the folder itself. Entries are listed
// first: removing while iterating can skip some on the Switch's filesystem.
void EmptyDirectory(const fs::path& directory) {
    std::error_code ec;
    std::vector<fs::path> entries;
    for (fs::directory_iterator it(directory, ec), end; !ec && it != end; it.increment(ec)) {
        entries.push_back(it->path());
    }
    for (const fs::path& entry : entries) {
        std::error_code entryEc;
        if (fs::is_directory(entry, entryEc)) EmptyDirectory(entry);
        fs::remove(entry, entryEc);
        if (entryEc) {
            std::cerr << "[basara3] nand: cannot remove " << entry.string() << ": "
                      << entryEc.message() << std::endl;
        }
    }
}

bool MakeDirectory(const fs::path& directory) {
    std::error_code ec;
    fs::create_directories(directory, ec);
    std::error_code statEc;
    const bool ready = fs::is_directory(directory, statEc);
    std::cerr << "[basara3] nand: " << directory.string() << (ready ? " ready" : " NOT created: ")
              << (ready ? "" : ec.message()) << std::endl;
    return ready;
}

// Sengoku BASARA 3 (title SB3J), whose save the game's "Data Sync" reads
fs::path OtherGameSave(const fs::path& root) {
    return root / "title" / "00010000" / "5342334a" / "data" / "share" / "savedata.bin";
}

constexpr uint32_t kSdaBase = 0x808FA520u;
constexpr uint32_t kSaveDataPtr = kSdaBase - 0x7060u;  // sSaveData
constexpr uint32_t kIoBuffer = 0x21BF8u;               // in it: the other game's I/O buffer
constexpr uint32_t kRecord = 0x1A37Cu;                 // and its record of that save
constexpr uint32_t kSize = 0xF000u, kVersion = 0x291u;

// CRC-32 without the final complement, as the game checks its saves
uint32_t Crc(const std::vector<uint8_t>& bytes, size_t count) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < count; ++i) {
        crc ^= bytes[i];
        for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return crc;
}

// The game's own writer of that file (0x8010D770) without its NAND write: the
// record as it stands, serialised into the I/O buffer, on a guest stack frame.
bool Serialise(CpuContext* cpu, uint32_t data, uint32_t buffer) {
    const CpuContext saved = *cpu;
    const uint32_t frame = cpu->gpr[1] - 0x400u;
    Memory::Write32(frame, cpu->gpr[1]);
    cpu->gpr[1] = frame;
    const uint32_t stream = frame + 0x10u, serialiser = frame + 0x28u;
    auto call = [cpu](uint32_t target, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
        cpu->gpr[3] = a; cpu->gpr[4] = b; cpu->gpr[5] = c; cpu->gpr[6] = d;
        cpu->gpr[7] = 0; cpu->gpr[8] = 0;
        InvokeIndirectCpu(target, cpu);
        return cpu->gpr[3];
    };
    for (uint32_t i = 0; i < kSize; i += 4) Memory::Write32(buffer + i, 0);
    call(0x806824ACu, serialiser, 0, 0, 0);
    call(0x8068A158u, stream, buffer, kSize, 2);
    const bool written = call(0x80684170u, serialiser, stream, kVersion, data + kRecord) != 0;
    if (written) call(0x8068A258u, stream, 0, 0, 0);
    call(0x8068A17Cu, stream, 0xFFFFFFFFu, 0, 0);
    call(0x806824B0u, serialiser, 0xFFFFFFFFu, 0, 0);
    *cpu = saved;
    return written;
}

} // namespace

// Once a pad read, on the game's thread. "Data Sync" fails for a player without a
// Sengoku BASARA 3 save; this gives them an empty one, made by the game itself,
// so nothing is carried over and the sync no longer fails. A save that is there
// already is never touched.
void b3::SyncSaveApply() {
    static int reads = 0;
    static bool done = false;
    if (done || ++reads < 600) return;  // past the boot, the game's objects made
    CpuContext* cpu = CurrentCpuContext();
    const uint32_t data = Memory::Read32(kSaveDataPtr);
    if (cpu == nullptr || data == 0 || !Memory::Contains(data + kIoBuffer, 4)) return;
    const uint32_t buffer = Memory::Read32(data + kIoBuffer);
    if (buffer == 0 || !Memory::Contains(buffer, kSize)) return;
    done = true;

    const fs::path root = RuntimeNandPath::DiscoverNandRootPath();
    std::error_code ec;
    if (root.empty() || fs::exists(OtherGameSave(root), ec) || ec) return;
    if (!Serialise(cpu, data, buffer)) {
        SwitchBootLogExternal("[sync] could not make the empty Sengoku BASARA 3 save");
        return;
    }
    std::vector<uint8_t> bytes(kSize);
    for (uint32_t i = 0; i < kSize; ++i) bytes[i] = Memory::Read8(buffer + i);
    const uint32_t crc = Crc(bytes, kSize - 4);
    for (int i = 0; i < 4; ++i) bytes[kSize - 4 + i] = static_cast<uint8_t>(crc >> (24 - 8 * i));
    std::ofstream file(OtherGameSave(root), std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    file.close();
    if (!file) {
        fs::remove(OtherGameSave(root), ec);  // never leave half a save
        SwitchBootLogExternal("[sync] could not write the empty Sengoku BASARA 3 save");
        return;
    }
    SwitchBootLogExternal("[sync] empty Sengoku BASARA 3 save written for Data Sync");
}

// From WiinxAfterDataSections (basara3_boot.cpp), before any guest code.
void Basara3PrepareNand() {
    const fs::path root = RuntimeNandPath::DiscoverNandRootPath();
    if (root.empty()) return;

    const fs::path tmp = root / "tmp";
    if (MakeDirectory(tmp)) EmptyDirectory(tmp);
    MakeDirectory(root / "title" / "00010004" / "5333484a" / "data");
    // The game's "Data Sync" reads Sengoku BASARA 3 (SB3J), another title:
    // share/savedata.bin here: the player's own, or an empty one (SyncSaveApply).
    MakeDirectory(root / "title" / "00010000" / "5342334a" / "data" / "share");
}
