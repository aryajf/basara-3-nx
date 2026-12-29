// Sengoku Basara 3 Utage: the translated code's guest accesses, float moves and
// calls in a leaner form (run 14, docs/STATUS.md).
//
// tools/lean-shards.py rewrites the generated shards to call these instead of
// the toolkit's helpers; nothing else includes this file, so the toolkit and
// the other game built on it stay as they are. What changes:
//
//  - An access names its base register and its displacement, and the test is
//    done on the base, so all fields read through one pointer share one test. A
//    displacement is at most 32 KiB.
//  - The test is arithmetic: is the base in the 512 MiB of cached addresses, in
//    which MEM1 and MEM2 lie? Behind them stands one block of host memory of
//    the same size (basara3_lean.cpp), so any such address has a place, and
//    where it is needs no table. The toolkit's form looks the place up: every
//    load waited for another load first, following a pointer cost twice the
//    time, and a quarter of the game thread's samples in battle stood on that
//    first load (run 23). A wild pointer into the gap reads zeros instead of
//    ending the game, and a store into the game's code is a store, as on the
//    console (the toolkit ends the game; this one never does it). The
//    locked cache is a second place, asked for after the first: animation and
//    skinning run through it, 2.4 million accesses a second in battle, and in
//    build 39, which had forgotten it, each saved and restored every register
//    (run 25: slower than before). The other addresses - uncached, physical,
//    devices - go the slow way.
//  - r1 always points into RAM, and so does an address in MEM1 the compiler
//    knows (a global): accesses through them need no test at all.
//  - A single that comes from lfs and goes to stfs in the same block is moved
//    as it lies in memory; every other lfs is the host's conversion.
//  - Fused singles whose operands are known singles are computed as singles:
//    the console's own rounding (once), without two conversions per operation.
//  - GQR0 is zero for good in this game (only __OSPSInit writes it, and the
//    debugger's register restore, which never runs): psq_l/psq_st with it are
//    plain pairs of floats.
//  - Calls through a pointer reach translated code by one table probe.
//  - CR0 is three truths the compiler sees through, not bits of a stored word:
//    a compare and its branch are the host's compare and branch.
#pragma once

#include "abi_bridge.h"
#include "memory_access.h"

#include <cstdint>
#include <cstring>

#if !MKW_SLIM_GUEST_ACCESS
#error "guest_lean.h builds on the toolkit's short guest accesses (patch 0011)"
#endif

namespace Lean {

#define LEAN_INLINE __attribute__((always_inline)) inline
#define LEAN_HIDDEN __attribute__((visibility("hidden")))

using MemoryInline::GuestValue;
using MemoryInline::MaybeByteSwap;

// What to add to a guest address. Declared constant: set before guest code runs.
extern const LEAN_HIDDEN uintptr_t kBase __asm__("_ZN4Lean6g_baseE");
inline constexpr uint32_t kWindow = 0x80000000u, kWindowSize = 0x20000000u;
extern const LEAN_HIDDEN uintptr_t kLockedBase __asm__("_ZN4Lean12g_lockedBaseE");
inline constexpr uint32_t kLocked = 0xE0000000u, kLockedSize = 0x4000u;

// Where an access goes: a base register's value and a displacement.
struct At {
    uint32_t base;
    int32_t offset;
    LEAN_INLINE uint32_t guest() const { return base + static_cast<uint32_t>(offset); }
};
// The same through the stack pointer.
struct OnStack {
    uint32_t base;
    int32_t offset;
};

// (0x80000000 is the smallest number a register can hold, signed: the window is
// everything below its end, one compare)
LEAN_INLINE bool InWindow(uint32_t base) {
    return static_cast<int32_t>(base) < static_cast<int32_t>(kWindow + kWindowSize);
}
LEAN_INLINE uint8_t* Host(At a) { return reinterpret_cast<uint8_t*>(kBase + a.base) + a.offset; }
LEAN_INLINE bool InLocked(uint32_t base) { return (base & ~(kLockedSize - 1)) == kLocked; }
LEAN_INLINE uint8_t* LockedHost(At a) { return reinterpret_cast<uint8_t*>(kLockedBase + a.base) + a.offset; }
LEAN_INLINE uint8_t* Host(OnStack a) {
    return Host(At{a.base, a.offset});
}

template <typename To, typename From>
LEAN_INLINE To Bits(From value) {
    static_assert(sizeof(To) == sizeof(From));
    To out;
    std::memcpy(&out, &value, sizeof(out));
    return out;
}

// ---- Integers ----

template <typename T>
LEAN_INLINE T Read(At a) {
    T raw;
    if (InWindow(a.base)) [[likely]] std::memcpy(&raw, Host(a), sizeof(T));
    else if (InLocked(a.base)) std::memcpy(&raw, LockedHost(a), sizeof(T));
    else raw = MemoryInline::SlowRawRead<T>(a.guest());
    return MaybeByteSwap(raw);
}
template <typename T>
LEAN_INLINE T Read(OnStack a) {
    T raw;
    std::memcpy(&raw, Host(a), sizeof(T));
    return MaybeByteSwap(raw);
}
template <typename T>
LEAN_INLINE void Write(At a, T value) {
    const T raw = MaybeByteSwap(value);
    if (InWindow(a.base)) [[likely]] std::memcpy(Host(a), &raw, sizeof(T));
    else if (InLocked(a.base)) std::memcpy(LockedHost(a), &raw, sizeof(T));
    else MemoryInline::SlowRawWrite<GuestValue::Integer, T>(a.guest(), raw);
}
template <typename T>
LEAN_INLINE void Write(OnStack a, T value) {
    const T raw = MaybeByteSwap(value);
    std::memcpy(Host(a), &raw, sizeof(T));
}

template <typename A> LEAN_INLINE uint8_t Read8(A a) { return Read<uint8_t>(a); }
template <typename A> LEAN_INLINE uint16_t Read16(A a) { return Read<uint16_t>(a); }
template <typename A> LEAN_INLINE uint32_t Read32(A a) { return Read<uint32_t>(a); }
template <typename A> LEAN_INLINE void Write8(A a, uint8_t v) { Write<uint8_t>(a, v); }
template <typename A> LEAN_INLINE void Write16(A a, uint16_t v) { Write<uint16_t>(a, v); }
template <typename A> LEAN_INLINE void Write32(A a, uint32_t v) { Write<uint32_t>(a, v); }

// ---- Floats ----

using MemoryInline::SwapDouble;
using MemoryInline::SwapLoadedSingle;

// A value in guest memory as the host register holds it before the byte swap.
template <typename Raw, typename Word>
LEAN_INLINE Raw ReadRaw(At a) {
    Raw raw;
    if (InWindow(a.base)) [[likely]] std::memcpy(&raw, Host(a), sizeof(raw));
    else if (InLocked(a.base)) std::memcpy(&raw, LockedHost(a), sizeof(raw));
    else raw = Bits<Raw>(MemoryInline::SlowRawRead<Word>(a.guest()));
    return raw;
}
template <typename Raw, typename Word>
LEAN_INLINE Raw ReadRaw(OnStack a) {
    Raw raw;
    std::memcpy(&raw, Host(a), sizeof(raw));
    return raw;
}
template <GuestValue Kind, typename Word, typename Raw>
LEAN_INLINE void WriteRaw(At a, Raw raw) {
    if (InWindow(a.base)) [[likely]] std::memcpy(Host(a), &raw, sizeof(raw));
    else if (InLocked(a.base)) std::memcpy(LockedHost(a), &raw, sizeof(raw));
    else MemoryInline::SlowRawWrite<Kind, Word>(a.guest(), Bits<Word>(raw));
}
template <GuestValue Kind, typename Word, typename Raw>
LEAN_INLINE void WriteRaw(OnStack a, Raw raw) {
    std::memcpy(Host(a), &raw, sizeof(raw));
}

// lfs, as the single it is.
template <typename A>
LEAN_INLINE float LoadSingle(A a) { return SwapLoadedSingle(ReadRaw<float, uint32_t>(a)); }
// stfs of such a single.
template <typename A>
LEAN_INLINE void StoreSingle(A a, float value) {
    WriteRaw<GuestValue::Float, uint32_t>(a, SwapLoadedSingle(value));
}
// stfs of anything else: a value a single holds exactly is that single;
// the rest (a double never rounded, a NaN, a denormal) keeps the bit-level rule.
LEAN_INLINE float NarrowForStore(double value) {
    const float single = static_cast<float>(value);
    if (static_cast<double>(single) == value) [[likely]] return single;
    return Bits<float>(MemoryInline::ConvertPpcDoubleToSingleBits(value));
}
template <typename A>
LEAN_INLINE void WriteFloat32(A a, double value) { StoreSingle(a, NarrowForStore(value)); }

template <typename A>
LEAN_INLINE double ReadFloat64(A a) { return SwapDouble(ReadRaw<double, uint64_t>(a)); }
template <typename A>
LEAN_INLINE void WriteFloat64(A a, double value) {
    WriteRaw<GuestValue::Float, uint64_t>(a, SwapDouble(value));
}

// psq_l / psq_st of two floats (GQR0). The pair is two singles, first one high:
// the same eight bytes swapped as one double. A paired store reaches the gather
// pipe as two words (Integer).
template <typename A>
LEAN_INLINE double LoadPair(A a) { return SwapDouble(ReadRaw<double, uint64_t>(a)); }
template <typename A>
LEAN_INLINE void StorePair(A a, double pair) {
    WriteRaw<GuestValue::Integer, uint64_t>(a, SwapDouble(pair));
}

// ... and of one float (W = 1): the second lane reads as 1.0.
template <typename A>
LEAN_INLINE double LoadOne(A a) { return PpcPackPairedInline(LoadSingle(a), 1.0f); }
template <typename A>
LEAN_INLINE void StoreOne(A a, double pair) {
    WriteRaw<GuestValue::Integer, uint32_t>(a, SwapLoadedSingle(PpcGetPs0Inline(pair)));
}

// ---- Ranges the translator resolved once for several accesses ----

// (never null: the accesses' own tests go away)
LEAN_INLINE uint8_t* Some(uint8_t* host) {
    if (host == nullptr) __builtin_unreachable();
    return host;
}
template <bool NeedsRead, bool NeedsWrite>
LEAN_INLINE uint8_t* Range(At a) {
    return InWindow(a.base) ? Some(Host(a)) : InLocked(a.base) ? Some(LockedHost(a)) : nullptr;
}
template <bool NeedsRead, bool NeedsWrite>
LEAN_INLINE uint8_t* Range(OnStack a) { return Some(Host(a)); }

LEAN_INLINE float LoadResolvedSingle(const uint8_t* host, uint32_t offset, uint32_t address) {
    float raw;
    if (host != nullptr) [[likely]] std::memcpy(&raw, host + offset, sizeof(raw));
    else raw = Bits<float>(MemoryInline::SlowRawRead32(address));
    return SwapLoadedSingle(raw);
}
LEAN_INLINE void StoreResolvedSingle(uint8_t* host, uint32_t offset, uint32_t address, float value) {
    const float raw = SwapLoadedSingle(value);
    if (host != nullptr) [[likely]] std::memcpy(host + offset, &raw, sizeof(raw));
    else MemoryInline::SlowRawWriteFloat32(address, Bits<uint32_t>(raw));
}
LEAN_INLINE void WriteResolvedFloat32(uint8_t* host, uint32_t offset, uint32_t address, double value) {
    StoreResolvedSingle(host, offset, address, NarrowForStore(value));
}

// ---- Fused singles of known singles ----

LEAN_INLINE double Fmadds(double a, double c, double b) {
    return __builtin_fmaf(static_cast<float>(a), static_cast<float>(c), static_cast<float>(b));
}
LEAN_INLINE double Fmsubs(double a, double c, double b) {
    return __builtin_fmaf(static_cast<float>(a), static_cast<float>(c), -static_cast<float>(b));
}
LEAN_INLINE double Fnmadds(double a, double c, double b) { return -Fmadds(a, c, b); }
LEAN_INLINE double Fnmsubs(double a, double c, double b) { return -Fmsubs(a, c, b); }

// ---- CR0 ----

struct Condition {
    bool lt = false, gt = false, eq = false;
};
template <typename T>
LEAN_INLINE void Compare(Condition& c, T a, T b) {
    c.lt = a < b;
    c.gt = a > b;
    c.eq = a == b;
}
LEAN_INLINE void CompareFloat(Condition& c, double a, double b) {  // (unordered: none of them)
    c.lt = __builtin_isless(a, b);
    c.gt = __builtin_isgreater(a, b);
    c.eq = a == b;
}
// The instruction's own number, as PpcCrLogicalResident takes it.
template <uint32_t Op>
LEAN_INLINE bool CrLogical(bool a, bool b) {
    return PpcCrLogicalResident((a ? 0x80000000u : 0u) | (b ? 0x40000000u : 0u), Op, 0, 0, 1) >> 31;
}
// mfcr
LEAN_INLINE uint32_t Pack(uint32_t cr, uint32_t xer, Condition c) {
    const uint32_t so = c.lt || c.gt || c.eq ? xer >> 31 : 1u;
    return (cr & 0x0FFFFFFFu) | (c.lt ? 0x80000000u : 0u) | (c.gt ? 0x40000000u : 0u) | (c.eq ? 0x20000000u : 0u) | so << 28;
}

// ---- Calls ----

// Where a guest function's translation starts, for calls through a pointer.
struct CallEntry {
    uint32_t target;
    void (*entry)(CpuContext*);
};
inline constexpr uint32_t kCallEntries = 2048;
extern LEAN_HIDDEN CallEntry g_calls[kCallEntries];  // basara3_lean.cpp
void IndirectCallMiss(uint32_t target, CpuContext* ctx);

LEAN_INLINE CallEntry& CallSlot(uint32_t target) {
    return g_calls[((target >> 2) ^ (target >> 13)) & (kCallEntries - 1)];
}
LEAN_INLINE void IndirectCall(uint32_t target, CpuContext* ctx) {
    const CallEntry& call = CallSlot(target);
    if (call.target == target) [[likely]] call.entry(ctx);
    else IndirectCallMiss(target, ctx);
}

// A call to a fixed address. Translated code whose nonvolatile FPRs the
// dispatcher restores gets that and nothing else; natives go the ordinary way.
template <uint32_t Target>
__attribute__((noinline)) void GuardedDirectCall(CpuContext* ctx) {
    PpcNonvolatileFprGuard guard(ctx, KnownTranslatedCpuCall<Target>::kNonvolatileFprWriteMask);
    KnownTranslatedCpuCall<Target>::Entry(ctx);
}
template <uint32_t Target>
LEAN_INLINE void DirectCall(CpuContext* ctx) {
    if constexpr (KnownNativeCpuCall<Target>::kAvailable || KnownTypedNativeCpuCall<Target>::kAvailable ||
                  !KnownTranslatedCpuCall<Target>::kAvailable) {
        InvokeDirectCpu<Target>(ctx);
    } else if constexpr (KnownTranslatedCpuCall<Target>::kNonvolatileFprWriteMask == 0) {
        KnownTranslatedCpuCall<Target>::Entry(ctx);
    } else {
        GuardedDirectCall<Target>(ctx);
    }
}

}  // namespace Lean
