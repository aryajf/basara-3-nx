// (included by main.cpp) what memory.cpp asks of the rest of the runtime
namespace GuestFlat {
bool g_requiresCheckedAccess = true;
void Initialize(const std::vector<RegionRequest>& regions) {
    for (const RegionRequest& r : regions) {
        if (r.backing == Backing::Mem2 && g_mem2 == nullptr) {
            g_mem2Size = r.size;
            // (MEM1 and MEM2 in one window of 512 MiB: guest_lean.h)
            g_mem1 = static_cast<uint8_t*>(std::aligned_alloc(65536, 0x20020000u)) + 65536;
            g_mem2 = g_mem1 + 0x10000000u;
            std::memset(g_mem2, 0, r.size);
        }
        if (r.backing == Backing::Owned) {
            g_owned[r.base] = static_cast<uint8_t*>(std::calloc(1, r.size + 64));
        }
    }
    std::memset(g_mem1, 0, 0x01800000u);
}
uint8_t* HostPointer(uint32_t a) {
    if (g_owned.count(a)) return g_owned[a];
    return (a & 0x1FFFFFFFu) >= 0x10000000u ? g_mem2 + (a & 0x0FFFFFFFu) : g_mem1 + (a & 0x1FFFFFFFu);
}
void ProtectDeferredRange(uint32_t, size_t) {}
void UnprotectDeferredRange(uint32_t, size_t) {}
}
namespace RecompMod {
std::atomic<uint8_t> g_executableWriteGuardPages[kExecutableWriteGuardPageCount]{};
std::atomic<uint8_t> g_executableWriteGuardCoarsePages[kExecutableWriteGuardCoarsePageCount]{};
std::atomic<uint8_t> g_executableWriteGuardMidPages[kExecutableWriteGuardMidPageCount]{};
uint32_t CurrentTranslatedExecutionAddress() noexcept { return 0; }
}
#include "mark_guard.inc"  // MarkExecutableGuardPages, cut from recomp_mod_loader.cpp by run.sh
static std::vector<std::pair<uint32_t, uint32_t>> g_code;
static void Code(uint32_t start, uint32_t end) {
    for (uint32_t alias : {0x80000000u, 0xC0000000u, 0u}) {
        g_code.push_back({start | alias, end | alias});
        MarkExecutableGuardPages(start | alias, end | alias);
    }
}
namespace RecompMod {
bool HandleExecutableWrite(uint32_t address, size_t length, uint64_t value) {
    for (const auto& [start, end] : g_code) {
        if (address < end && uint64_t{address} + length > start) {
            Note(0xC0DE000000000000ull | address);
            Note(value);
            return true;  // (reported and refused)
        }
    }
    return false;
}
}
namespace SystemBridge { void DumpCpuState(const CpuContext*) {} }

static void Boot() {
    Code(0x00004000u, 0x0081CEA0u);  // the game's .text
    Memory::Init(Memory::Config::WiiDefaults());
    Code(0x00F00000u, 0x00F00800u);  // code from a 1 MiB page's first byte, registered after
    Code(0x01000800u, 0x01001000u);
    Memory::RefreshWritableFastPathsForExecutableRanges();
    Code(0x01200000u, 0x01200100u);  // and one with no refresh after it
}
struct Deferred { uint32_t start; size_t length; };
static bool Arrived(void* user) {
    const Deferred d = *static_cast<Deferred*>(user);
    delete static_cast<Deferred*>(user);
    Note(0xEFB0000000000000ull | d.start);
    std::memset(g_mem1 + (d.start & 0x01FFFFFFu), static_cast<int>(d.start >> 5), d.length);
    return true;
}
static void Defer(uint32_t start, size_t length) { Memory::RegisterDeferredRead(start, length, Arrived, new Deferred{start, length}); }
