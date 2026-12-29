// Translated functions as the translator wrote them against the same functions
// after tools/lean-shards.py: linked into two programs around the toolkit's own
// memory.cpp, each prints what every function did to the registers and to
// memory from the same random start. run.sh compares the two.
#include "ppc_runtime.h"
#include "memory.h"
#include "recomp_mod_loader.h"
#include "guest_flat_memory.h"
#include "abi_bridge.h"
#include "lean/guest_lean.h"

#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <sys/wait.h>
#include <unistd.h>
#include "lean/guest_map.inc"

static uint64_t g_hash;
static bool g_show = false;  // (one function named: print everything it left)
static void Note(uint64_t v) {
    if (g_show) std::printf("  %016" PRIx64 "\n", v);
    g_hash = (g_hash ^ v) * 1099511628211ull;
    g_hash ^= g_hash >> 29;
}
extern "C" void GX_HLE_FIFO_Write32(uint32_t v) { Note(0x4F1F000000000000ull | v); }
extern "C" void GX_HLE_FIFO_Write16(uint16_t v) { Note(0x2F1F000000000000ull | v); }
extern "C" void GX_HLE_FIFO_Write8(uint8_t v) { Note(0x1F1F000000000000ull | v); }
extern "C" void GX_HLE_FIFO_WriteFloat(float v) { uint32_t b; std::memcpy(&b, &v, 4); GX_HLE_FIFO_Write32(b); }
static uint8_t *g_mem1, *g_mem2;
static std::map<uint32_t, uint8_t*> g_owned;
static size_t g_mem2Size = 0;
#include "stubs.inc"  // (guest-access/stubs.inc, copied by run.sh)
#include "table.inc"

void SystemBridge::DumpCpuState(const CpuContext*) {}

static uint64_t g_seed;
static bool g_flush = false;  // this round runs with NI on
static uint64_t Random() {
    g_seed ^= g_seed << 13; g_seed ^= g_seed >> 7; g_seed ^= g_seed << 17;
    return g_seed * 0x2545F4914F6CDD1Dull;
}
constexpr uint32_t kWindow = 0x80A00000u, kWindowSize = 0x20000u, kStack = 0x809F2000u;
constexpr uint32_t kLockedCache = 0xE0000000u, kLockedBytes = 0x4000u;
static uint8_t* g_locked = nullptr;  // (animation works in it: one pointer in eight)
static uint32_t Pointer() {
    if (Random() % 8 == 0) return kLockedCache + 0x1000u + static_cast<uint32_t>(Random() % 0x2000u & ~31u);
    return kWindow + 0x8000u + static_cast<uint32_t>(Random() % 0x10000u & ~31u);
}
static float Single() {
    const uint64_t r = Random();
    switch (r % 8) {
    case 0: return 0.0f;
    case 1: return 1.0f;
    case 2: return static_cast<float>(static_cast<int32_t>(r >> 40) - 0x800000) / 256.0f;
    default: return static_cast<float>(static_cast<int32_t>(r >> 44) - 0x80000) / 262144.0f;
    }
}
// Small whole numbers, read as floats, are denormals. With NI on (how the game
// runs) the lean code widens those to zero, as every arithmetic operation of
// the console would take them; the old code kept them. So they are only put in
// memory for the rounds with NI off, where both must agree on them too.
static uint32_t Word() {
    const uint64_t r = Random();
    if (r % 16 < 7) { const float f = Single(); uint32_t b; std::memcpy(&b, &f, 4); return b; }
    if (r % 16 < 12) return Pointer();
    if (r % 16 < 15) return g_flush ? 0u : static_cast<uint32_t>(r >> 32) % 7;
    // (a large float, or an address nothing lives at. Not simply any bits: next
    // to the smallest single the old form rounds twice, and memory outside the
    // window keeps what earlier functions left)
    return (static_cast<uint32_t>(r >> 32) & 0x8BFFFFFFu) | 0x44000000u;
}
static uint8_t* Place(uint32_t at) { return at >= kLockedCache ? g_locked + (at - kLockedCache) : g_mem1 + (at & 0x1FFFFFFF); }
static void Fill(uint32_t at, uint32_t size) {
    for (uint32_t i = 0; i < size; i += 4) {
        const uint32_t w = __builtin_bswap32(Word());
        std::memcpy(Place(at) + i, &w, 4);
    }
}
static void NoteMemory(uint32_t at, uint32_t size) {
    for (uint32_t i = 0; i < size; i += 4) {
        uint32_t w; std::memcpy(&w, Place(at) + i, 4);
        w = __builtin_bswap32(w);
        if ((w & 0x7F800000u) == 0x7F800000u && (w & 0x7FFFFFu)) w = 0x7FC00000u;  // (any NaN is a NaN)
        // (a pair stored as if it were a scalar: undefined, and different)
        if (g_flush && (w & 0x7F800000u) == 0) w = 0;
        Note(w);
    }
}
// A register's lanes: a pair of singles and a double look different; a NaN in
// either reading is only a NaN.
static uint64_t Canonical(uint64_t v) {
    const auto nan = [](uint64_t bits) { return (bits & 0x7F800000ull) == 0x7F800000ull && (bits & 0x7FFFFFull); };
    if ((v & 0x7FF0000000000000ull) == 0x7FF0000000000000ull && (v & 0xFFFFFFFFFFFFFull)) v = (v & ~(1ull << 63)) | 1ull << 51;
    if (nan(v >> 32)) v = (v & 0xFFFFFFFFull) | 0x7FC00000ull << 32;
    if (nan(v & 0xFFFFFFFFull)) v = (v & ~0xFFFFFFFFull) | 0x7FC00000ull;
    return v;
}

#include "values.inc"

int main(int argc, char** argv) {
    if (argc > 2 && std::strcmp(argv[1], "values") == 0) return Values(std::atoi(argv[2]));
    const int rounds = std::atoi(argv[1]);
    const uint64_t seed = std::strtoull(argv[2], nullptr, 0);
    const char* only = argc > 3 ? argv[3] : nullptr;
    Boot();
    if (Lean::FindMemory() == 0) return 2;
    g_locked = reinterpret_cast<uint8_t*>(Lean::g_lockedBase + kLockedCache);
    g_show = only && std::strcmp(only, "-");
    const int slice = argc > 5 ? std::atoi(argv[4]) : 0, slices = argc > 5 ? std::atoi(argv[5]) : 1;
    int index = 0;
    for (const Entry& f : kFunctions) {
        const int number = index++;
        if (number % slices != slice || (only && std::strcmp(only, "-") && std::strcmp(only, f.name))) continue;
        // (a process each: random registers can send even the original into a
        // crash, and that must not take the functions after it along)
        std::fflush(stdout);
        if (const pid_t child = fork(); child != 0) {
            int status = 0;
            if (child < 0 || waitpid(child, &status, 0) != child) return 3;
            if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) std::printf(" crash 0\n");
            continue;
        }
        std::setvbuf(stdout, nullptr, _IONBF, 0);
        std::printf(g_show ? "%s\n" : "%s", f.name);
        int faults = 0;
        std::memset(g_mem1, 0, 0x01800000u);  // (what an earlier function left in a global is not this one's start)
        for (int round = 0; round < rounds; ++round) {
            g_seed = (seed * 1000003u + static_cast<uint64_t>(number) * 7919u + round) * 0x9E3779B97F4A7C15ull | 1;
            g_hash = 1469598103934665603ull;
            g_flush = round & 1;
            Fill(kWindow, kWindowSize);
            Fill(kLockedCache, kLockedBytes);
            Fill(kStack - 0x400, 0x800);
            for (uint32_t i = 0; i < 0x400; i += 16) {  // (a function's end takes the caller's r1 from here)
                const uint32_t w = __builtin_bswap32(kStack + 0x40 + static_cast<uint32_t>(Random() % 0x300u & ~15u));
                std::memcpy(g_mem1 + (kStack & 0x1FFFFFFF) + i, &w, 4);
            }
            alignas(64) static CpuContext ctx;
            std::memset(static_cast<void*>(&ctx), 0, sizeof(ctx));
            for (int r = 0; r < 32; ++r) ctx.gpr[r] = r >= 3 && r < 11 && Random() % 4 ? Pointer() : Word();
            ctx.gpr[1] = kStack;
            ctx.gpr[2] = 0x808FC1C0u;
            ctx.gpr[13] = 0x808FA520u;
            for (int r = 0; r < 32; ++r) {
                const uint64_t kind = Random() % 4;
                if (kind == 0) {  // a pair of singles
                    ctx.fpr[r].d = PpcPackPairedInline(Single(), Single());
                } else {
                    ctx.fpr[r].d = Single();
                }
            }
            ctx.cr = static_cast<uint32_t>(Random());
            ctx.fpscr = g_flush ? 4 : 0;
            MkwApplyHostNiMode(ctx.fpscr);
            bool faulted = false;
            try {
                f.run(&ctx);
                for (int r = 0; r < 32; ++r) Note(ctx.gpr[r]);
                for (int r = 0; r < 32; ++r) {
                    uint64_t v; std::memcpy(&v, &ctx.fpr[r], 8); Note(Canonical(v));
                }
                Note(ctx.cr & 0x0FFFFFFFu);  // (CR0 means nothing to a caller, and the lean code leaves it out)
                Note(ctx.xer); Note(ctx.ctr); Note(ctx.lr);
            } catch (const Memory::AccessViolation&) {
                ++faults;
                faulted = true;
                Note(0xFA017);
            }
            NoteMemory(kWindow, kWindowSize);
            NoteMemory(kLockedCache, kLockedBytes);
            NoteMemory(kStack - 0x400, 0x800);
            if (g_show) std::printf("round %d\n", round);
            // (random pointers fault often; what a fault leaves behind is compared
            // by nobody, and one that wrapped below its mapping is only seen by
            // the old form)
            if (faulted) std::printf(" fault");
            else std::printf(" %08x", static_cast<uint32_t>(g_hash ^ (g_hash >> 32)));
        }
        std::printf(" %d\n", faults);
        _exit(0);
    }
    return 0;
}
