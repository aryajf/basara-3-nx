// Sengoku Basara 3 Utage: the translated code's guest accesses, float moves and
// calls in a leaner form (run 14, docs/STATUS.md).
//
// tools/lean-shards.py rewrites the generated shards to call these instead of
// the toolkit's helpers; nothing else includes this file, so the toolkit and
// the other game built on it stay as they are. What changes:
//
//  - An access names its base register and its displacement. The page look-up is
//    done on the base, through tables the compiler may take as constant, so all
//    fields read through one pointer share one look-up (each access had its own:
//    an adrp, a shift, a load and a test for every guest load and store).
//    A displacement is at most 32 KiB, and guest RAM is contiguous in host
//    memory, so an access next to its base's page is still in that mapping.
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

// The toolkit's own tables, declared constant: they are filled before guest
// code runs. The one later change is a page of readable entries going to zero
// while a copy of the frame buffer into it is pending, which a function that
// already looked the page up may miss: it would have to start the copy itself
// and read it back through a pointer it had read through before.
extern const LEAN_HIDDEN uintptr_t kReadable[MemoryInline::kPageCount]
    __asm__("_ZN12MemoryInline22g_fullReadablePageBiasE");
extern const LEAN_HIDDEN uintptr_t kWritable[MemoryInline::kPageCount]
    __asm__("_ZN12MemoryInline22g_fullWritablePageBiasE");
extern const LEAN_HIDDEN uintptr_t kMapped[MemoryInline::kPageCount]
    __asm__("_ZN12MemoryInline14g_fullPageBiasE");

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

LEAN_INLINE uintptr_t Bias(const uintptr_t (&table)[MemoryInline::kPageCount], uint32_t base) {
    if (__builtin_constant_p(base) && base - 0x80000000u < 0x01800000u) {
        const uintptr_t bias = kMapped[0x800];  // (all of MEM1 is one piece of host memory)
        if (bias == 0) __builtin_unreachable();
        return bias;
    }
    return table[base >> MemoryInline::kPageShift];
}
LEAN_INLINE uint8_t* Host(uintptr_t bias, uint32_t base, int32_t offset) {
    return reinterpret_cast<uint8_t*>(bias + base) + offset;
}
LEAN_INLINE uint8_t* Host(OnStack a) { return Host(Bias(kMapped, a.base), a.base, a.offset); }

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
    const uintptr_t bias = Bias(kReadable, a.base);
    T raw;
    if (bias != 0) [[likely]] std::memcpy(&raw, Host(bias, a.base, a.offset), sizeof(T));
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
    const uintptr_t bias = Bias(kWritable, a.base);
    if (bias != 0) [[likely]] std::memcpy(Host(bias, a.base, a.offset), &raw, sizeof(T));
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
    const uintptr_t bias = Bias(kReadable, a.base);
    Raw raw;
    if (bias != 0) [[likely]] std::memcpy(&raw, Host(bias, a.base, a.offset), sizeof(raw));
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
    const uintptr_t bias = Bias(kWritable, a.base);
    if (bias != 0) [[likely]] std::memcpy(Host(bias, a.base, a.offset), &raw, sizeof(raw));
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
    if constexpr (NeedsWrite) {
        const uintptr_t bias = Bias(kWritable, a.base);
        if (bias == 0 || (NeedsRead && Bias(kReadable, a.base) == 0)) return nullptr;
        return Some(Host(bias, a.base, a.offset));
    } else {
        const uintptr_t bias = Bias(kReadable, a.base);
        return bias != 0 ? Some(Host(bias, a.base, a.offset)) : nullptr;
    }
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
