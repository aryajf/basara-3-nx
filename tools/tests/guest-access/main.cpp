// The short guest accesses (patch 0011) against the full ones: this file is
// built twice, with and without WIINX_SLIM_GUEST_ACCESS_TEST, around the
// toolkit's own memory.cpp, and both programs print what the same random
// accesses did - values, device traffic, faults, memory. run.sh compares them.
// `values` checks the arithmetic of that patch against the rules it replaces.
#include "ppc_runtime.h"
#include "memory.h"
#include "recomp_mod_loader.h"
#include "guest_flat_memory.h"
#include "isa/ppc_isa_quantized.h"
#include "isa/ppc_isa_cr.h"

#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

// ---------- the rest of the runtime, as memory.cpp needs it
static uint64_t g_hash = 1469598103934665603ull;
static void Note(uint64_t v) {
    g_hash = (g_hash ^ v) * 1099511628211ull;
    g_hash ^= g_hash >> 29;
}
static uint64_t g_fifoWrites = 0;
extern "C" void GX_HLE_FIFO_Write32(uint32_t v) { ++g_fifoWrites; Note(0x4F1F000000000000ull | v); }
extern "C" void GX_HLE_FIFO_Write16(uint16_t v) { ++g_fifoWrites; Note(0x2F1F000000000000ull | v); }
extern "C" void GX_HLE_FIFO_Write8(uint8_t v) { ++g_fifoWrites; Note(0x1F1F000000000000ull | v); }
extern "C" void GX_HLE_FIFO_WriteFloat(float v) { uint32_t b; std::memcpy(&b, &v, 4); GX_HLE_FIFO_Write32(b); }

static uint8_t *g_mem1, *g_mem2;
static std::map<uint32_t, uint8_t*> g_owned;
static size_t g_mem2Size = 0;
#include "stubs.inc"

// ---------- the operations, each a call of its own so that a fault found
// inside is thrown out of a function that knows nothing of it
#define OP __attribute__((noinline))
static double D(uint64_t b) { double v; std::memcpy(&v, &b, 8); return v; }
static uint64_t B(double v) { uint64_t b; std::memcpy(&b, &v, 8); return b; }
using namespace MemoryInline;
OP uint64_t Do(int op, uint32_t a, uint64_t v) {
    switch (op) {
    case 0: return FlatRead8(a);
    case 1: return FlatRead16(a);
    case 2: return FlatRead32(a);
    case 3: return B(FlatReadFloat32(a));
    case 4: return B(FlatReadFloat64(a));
    case 5: FlatWrite8(a, v); return 0;
    case 6: FlatWrite16(a, v); return 0;
    case 7: FlatWrite32(a, v); return 0;
    case 8: FlatWriteFloat32(a, D(v)); return 0;
    case 9: FlatWriteFloat64(a, D(v)); return 0;
    case 10: FlatWriteRam8(a, v); return 0;
    case 11: FlatWriteRam16(a, v); return 0;
    case 12: FlatWriteRam32(a, v); return 0;
    case 13: FlatWriteRamFloat32(a, D(v)); return 0;
    case 14: FlatWriteRamFloat64(a, D(v)); return 0;
    case 15: return ReadStack8(a) + (uint64_t{ReadStack16(a)} << 8) + (uint64_t{ReadStack32(a)} << 32);
    case 16: return ReadStack64(a);
    case 17: return B(PpcLoadPairPsqFloatFastInline(a));
    case 18: return B(PpcLoadSinglePsqFloatFastInline(a));
    case 19: PpcStorePairPsqFloatFastInline(a, D(v)); return 0;
    case 20: PpcStoreSinglePsqFloatFastInline(a, D(v)); return 0;
    case 21: return B(PpcLoadPairPsqIntegerFastInline<int16_t>(a, v & 63));
    case 22: return B(PpcLoadSinglePsqQuantizedFastInline<uint8_t>(a, v & 63));
    case 23: PpcStorePairPsqQuantizedFastInline<int16_t>(a, D(v & 0x7FFFFFFF7FFFFFFFull), 8); return 0;
    case 24: PpcStorePairPsqQuantizedFastInline<uint8_t>(a, D(v & 0x7FFFFFFF7FFFFFFFull), 61); return 0;
    }
    return 0;
}
template <uint32_t Length, bool R, bool W>
OP uint64_t Range(uint32_t base, uint64_t v) {
    uint8_t* host = ResolveRangeHost(base, -8, Length, R, W);
    uint64_t sum = 0;
    if constexpr (R) {
        sum = sum * 31 + ReadResolved8(host, 0, base - 8);
        sum = sum * 31 + ReadResolved16(host, 2, base - 6);
        sum = sum * 31 + ReadResolved32(host, 4, base - 4);
        sum = sum * 31 + B(ReadResolvedFloat32(host, 8, base));
        sum = sum * 31 + B(ReadResolvedFloat64(host, 8, base));
        sum = sum * 31 + B(PpcLoadPairPsqFloatResolvedInline(host, 8, base));
        sum = sum * 31 + B(PpcLoadSinglePsqFloatResolvedInline(host, Length - 4, base + Length - 12));
        const auto pair = ReadResolvedPair32(host, 8);
        if (!pair.valid) {
            sum = sum * 31 + ReadResolved32(host, 8, base);
            sum = sum * 31 + ReadResolved32(host, 12, base + 4);
        } else {
            sum = (sum * 31 + pair.first) * 31 + pair.second;
        }
    }
    if constexpr (W) {
        WriteResolved8(host, 0, base - 8, v);
        WriteResolved16(host, 2, base - 6, v >> 8);
        WriteResolved32(host, 4, base - 4, v >> 16);
        WriteResolvedFloat32(host, 8, base, D(v));
        PpcStoreSinglePsqFloatResolvedInline(host, 12, base + 4, D(v));
        WriteResolvedFloat64(host, Length - 8, base + Length - 16, D(v));
        PpcStorePairPsqFloatResolvedInline(host, Length - 8, base + Length - 16, D(~v));
        if (!WriteResolvedPair32(host, 8, v * 3)) {
            WriteResolved32(host, 8, base, (v * 3) >> 32);
            WriteResolved32(host, 12, base + 4, v * 3);
        }
    }
    return sum;
}

// (through pointers the compiler cannot see through, as calls between the
// translated files are: seeing the functions, it takes them for ones that
// never throw - the short form's calls are hidden from it - and drops the catch)
using RangeOp = uint64_t (*)(uint32_t, uint64_t);
static uint64_t (*volatile g_do)(int, uint32_t, uint64_t) = Do;
static volatile RangeOp g_range[] = {Range<48, true, false>, Range<48, false, true>, Range<256, true, true>, Range<20, true, true>};

static uint64_t g_seed;
static uint64_t Random() {
    g_seed ^= g_seed << 13; g_seed ^= g_seed >> 7; g_seed ^= g_seed << 17;
    return g_seed * 0x2545F4914F6CDD1Dull;
}
static uint64_t Value() {
    uint64_t v = Random();
    switch (Random() % 6) {
    case 0: return 0;
    case 1: return (v & 0x800FFFFFFFFFFFFFull) | ((870 + v % 40 + 0ull) << 52);         // about a single's least
    case 2: { float f; uint32_t b = v; std::memcpy(&f, &b, 4); return B(f); }
    case 3: return v & (Random() | Random());
    case 4: return B((double)(int32_t)v / 1024.0);
    }
    return v;
}
static uint32_t Address() {
    static const uint32_t bases[] = {0x80000000u, 0xC0000000u, 0x00000000u, 0x90000000u, 0xD0000000u, 0x10000000u};
    const uint64_t r = Random();
    const uint32_t base = bases[(r >> 8) % 6];
    const uint32_t size = (base & 0x10000000u) ? static_cast<uint32_t>(g_mem2Size) : 0x01800000u;
    uint32_t a = base + static_cast<uint32_t>((r >> 16) % size);
    switch (r % 16) {
    case 0: case 1: a = (a & ~0xFFFFFu) - 12 + (r >> 60); break;             // across a 1 MiB page
    case 2: case 3: a = (a & ~0xFFFu) - 12 + (r >> 60); break;               // across a 4 KiB page
    case 4: a = 0xE0000000u + static_cast<uint32_t>((r >> 16) % 0x4010); break;
    case 5: a = 0x80800000u + static_cast<uint32_t>((r >> 16) % 0x100000); break;  // code, then data
    case 6: a = 0xCC008000u; break;                                          // the gather pipe
    case 7: a = 0xCC000000u + static_cast<uint32_t>((r >> 16) % 0x7000); break;   // devices
    case 8: a = static_cast<uint32_t>(r >> 32); break;                       // anywhere
    case 9: a = base + size - 12 + (r >> 60); break;                         // the end of memory
    }
    return a;
}

static int Accesses(int count, uint64_t seed) {
    g_seed = seed * 0x9E3779B97F4A7C15ull | 1;
    Boot();
    for (uint32_t i = 0; i < 0x01800000u; i += 8) { const uint64_t v = Value(); std::memcpy(g_mem1 + i, &v, 8); }
    for (size_t i = 0; i < g_mem2Size; i += 64) { const uint64_t v = Value(); std::memcpy(g_mem2 + i, &v, 8); }
    uint64_t faults = 0;
    for (int n = 0; n < count; ++n) {
        const uint32_t a = Address();
        const uint64_t v = Value();
        const int op = Random() % 33;
        if (Random() % 4096 == 0) MkwApplyHostNiMode((Random() & 1) ? 4 : 0);
        if (Random() % 512 == 0) Defer(0x80A00000u + (Random() % 0x400000u & ~31u), 64 + Random() % 4096);
        if (Random() % 2048 == 0) Memory::ClearDeferredReads();
        uint64_t result = 0;
        // (the stack reads never looked for pending copies; no stack has any)
        const uint32_t at = (op == 15 || op == 16) && a - 0x809F0000u < 0x00430000u ? a - 0x00500000u : a;
        try {
            result = op < 25 ? g_do(op, at, v) : g_range[(op - 25) / 2](a, v);
        } catch (const Memory::AccessViolation& e) {
            ++faults;
            result = 0xFA017ull;
        }
        Note(result);
        if (n % 5000 == 4999) std::printf("%d %016" PRIx64 "\n", n + 1, g_hash);
    }
    for (size_t i = 0; i < 0x01800000u; i += 8) { uint64_t v; std::memcpy(&v, g_mem1 + i, 8); Note(v); }
    for (size_t i = 0; i < g_mem2Size; i += 8) { uint64_t v; std::memcpy(&v, g_mem2 + i, 8); Note(v); }
    std::printf("selesai %016" PRIx64 ", %" PRIu64 " galat akses, %" PRIu64 " tulisan pipa\n", g_hash, faults, g_fifoWrites);
    return 0;
}

#if MKW_SLIM_GUEST_ACCESS
#include "values.inc"
#endif

int main(int argc, char** argv) {
    const int count = argc > 2 ? std::atoi(argv[2]) : 200000;
    const uint64_t seed = argc > 3 ? std::strtoull(argv[3], nullptr, 0) : 1;
#if MKW_SLIM_GUEST_ACCESS
    if (argc > 1 && std::strcmp(argv[1], "values") == 0) return Values(count, seed);
    if (argc > 1 && std::strcmp(argv[1], "entries") == 0) return Entries(count, seed);
#endif
    return Accesses(count, seed);
}
