// Host test of the toolkit's real scheduler (fiber_manager, os_thread,
// os_scheduler, os_sleep, os_alarm): what the main thread is left with when
// another thread's function returns. Run by run.sh, with and without
// basara3_threadexit.cpp. Only what lies outside the scheduler is stubbed.
#include "abi_bridge.h"
#include "fiber_manager.h"
#include "guest_os_layout.h"
#include "guest_globals.h"
#include "hle_stubs.h"
#include "memory.h"
#include "native_bindings.h"
#include "recomp_mod_loader.h"
#include "os_internal.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

extern "C" void OSSetAlarm_HLE_801a0870(CpuContext*);
extern "C" void OSCreateThread_HLE_801a9e84(CpuContext*);
extern "C" void OSDetachThread_HLE_801aa4ec(CpuContext*);

// ---- memory: MEM1 as one flat array, every access through the slow path ----
static std::vector<uint8_t> g_mem(0x01800000);
static uint8_t* At(uint32_t a, uint32_t n) {
    if (a < 0x80000000u || a - 0x80000000u + n > g_mem.size()) {
        std::printf("BAD ACCESS %08X\n", a);
        std::abort();
    }
    return &g_mem[a - 0x80000000u];
}
namespace MemoryInline {
PageEntry g_pageTable[kPageCount];
uintptr_t g_fullReadablePageBias[kPageCount];
uintptr_t g_fullWritablePageBias[kPageCount];
const SparseWritablePageTable* g_sparseWritablePageTables[kPageCount];
uint16_t Read16Slow(uint32_t a) { auto* p = At(a, 2); return uint16_t(p[0] << 8 | p[1]); }
uint32_t Read32Slow(uint32_t a) { auto* p = At(a, 4); return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
void Write16Slow(uint32_t a, uint16_t v) { auto* p = At(a, 2); p[0] = v >> 8; p[1] = uint8_t(v); }
void Write32Slow(uint32_t a, uint32_t v) { auto* p = At(a, 4); p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = uint8_t(v); }
}
bool Memory::Contains(uint32_t a, size_t n) { return a >= 0x80000000u && a - 0x80000000u + n <= g_mem.size(); }

// ---- the rest of the runtime ----
CpuContext& GetPersistentCpuContext() { static CpuContext c{}; return c; }
namespace OsHleInternal {
std::atomic<bool> g_interrupts_enabled{true};
uint64_t ReadSystemTime() {
    return uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count()) * 243 / 4;  // 60.75 MHz
}
}
using OsHleInternal::g_interrupts_enabled;
// As os_interrupt.cpp: the flag also goes into the current context.
static int32_t SetInterrupts(bool on) {
    if (const uint32_t context = Memory::Read32(0x800000D4)) {
        const uint16_t mode = Memory::Read16(context + 0x1A2);
        Memory::Write16(context + 0x1A2, on ? mode | 2 : mode & ~2);
    }
    return g_interrupts_enabled.exchange(on);
}
extern "C" int32_t OS__DisableInterrupts_801a65ac() { return SetInterrupts(false); }
extern "C" int32_t OS__RestoreInterrupts_801a65d4(int32_t l) { return SetInterrupts(l != 0); }
extern "C" int32_t OS__EnableInterrupts_801a65c0() { return SetInterrupts(true); }
bool OS_HLE_InterruptsEnabled() noexcept { return g_interrupts_enabled; }
void OS_HLE_SetInterruptsEnabled(bool e) noexcept { g_interrupts_enabled = e; }
void VI_HLE_ForceRetrace(CpuContext*) {}
void VI_HLE_PollRetrace(CpuContext*) {}
bool VI_HLE_IsAdvancingRetrace() { return false; }
void VI_HLE_WaitForNextRetracePoll() { std::this_thread::sleep_for(std::chrono::microseconds(100)); }
#include "stubs.inc"

// ---- the guest ----
constexpr uint32_t kMain = 0x80100000, kIdle = 0x80101000, kLoader = 0x80102000, kSave = 0x80103000;
constexpr uint32_t kAlarmHandler = 0x80010000, kLoaderFn = 0x80010100, kSaveFn = 0x80010200, kReadFn = 0x80010300, kRead = 0x80104000;
constexpr uint32_t kR13 = 0x808FA520;
static uint32_t R(uint32_t a) { return Memory::Read32(a); }
static uint32_t Current() { return R(0x800000E4); }

static void Call(void (*fn)(CpuContext*), uint32_t r3 = 0, uint32_t r4 = 0, uint32_t r5 = 0, uint32_t r6 = 0,
                 uint32_t r7 = 0, uint32_t r8 = 0, uint32_t r9 = 0) {
    CpuContext& c = GetPersistentCpuContext();
    c.gpr[13] = kR13;
    c.gpr[3] = r3; c.gpr[4] = r4; c.gpr[5] = r5; c.gpr[6] = r6; c.gpr[7] = r7; c.gpr[8] = r8; c.gpr[9] = r9;
    fn(&c);
}
// OSCancelAlarm is the game's own code: unlink it if it has not fired.
static void CancelAlarm(uint32_t alarm) {
    if (R(alarm) == 0) return;
    const uint32_t queue = kR13 - 0x6B48, prev = R(alarm + 0x10), next = R(alarm + 0x14);
    Memory::Write32(next ? next + 0x10 : queue + 4, prev);
    Memory::Write32(prev ? prev + 0x14 : queue, next);
    Memory::Write32(alarm, 0);
}
// OSSleepTicks as the game's (0x805C3A20): an alarm that resumes the thread.
static void SleepMs(uint32_t alarm, uint32_t ms) {
    const uint32_t self = Current();
    if (self == 0) return;
    Memory::Write32(alarm + 0x28, self);
    Call(OSSetAlarm_HLE_801a0870, alarm, 0, 0, ms * 60750, kAlarmHandler);
    Call(OSSuspendThread_HLE_801aa6a8, self);
    CancelAlarm(alarm);
}
static void AlarmHandler(CpuContext* c) {
    c->gpr[3] = R(c->gpr[3] + 0x28);
    OSResumeThread_HLE_801aa58c(c);
}
static int g_loaded = 0;
constexpr int kChunks = 40;
static void LoaderFn(CpuContext*) {
    for (; g_loaded < kChunks; ++g_loaded) SleepMs(0x80130000, 1);
    SleepMs(0x80130000, 60000);  // idle, as the game's loader is
}
static void SaveFn(CpuContext* c) { SleepMs(0x80130100, 20); c->gpr[3] = 7; }  // ...and returns

static int g_reads = 0;
static void ReadFn(CpuContext* c) {  // one asynchronous read (0x807EECC0)
    if (g_reads % 3 == 0) SleepMs(0x80130300, 1);
    ++g_reads;
    c->gpr[3] = 0;
}

static TranslatedFunctionInfo g_fns[4];
const TranslatedFunctionInfo* TranslatedFunctionRegistry::FindByAddressPtrSlow(uint32_t a) {
    for (auto& f : g_fns) if (f.address == a) return &f;
    return nullptr;
}
const RawDispatchRecord* TranslatedFunctionRegistry::FindRawByAddressPtrSlow(uint32_t) { return nullptr; }

static long Rss() {  // MB of address space: each host stack is 8 MB of it
    long pages = 0;
    if (FILE* f = std::fopen("/proc/self/statm", "r")) { if (std::fscanf(f, "%ld", &pages) != 1) pages = 0; std::fclose(f); }
    return pages * 4 / 1024;
}

int main() {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    g_fns[0].address = kAlarmHandler; g_fns[0].rawCpuInvoker = AlarmHandler; g_fns[0].entryPoint = (void*)AlarmHandler;
    g_fns[1].address = kLoaderFn;     g_fns[1].rawCpuInvoker = LoaderFn;     g_fns[1].entryPoint = (void*)LoaderFn;
    g_fns[2].address = kSaveFn;       g_fns[2].rawCpuInvoker = SaveFn;       g_fns[2].entryPoint = (void*)SaveFn;
    g_fns[3].address = kReadFn;       g_fns[3].rawCpuInvoker = ReadFn;       g_fns[3].entryPoint = (void*)ReadFn;
    RuntimeGuestOs::Layout l;
    l.run_queue = 0x80110000; l.run_queue_bits = 0x80110200; l.reschedule = 0x80110204;
    l.scheduler_disable_count = 0x80110208; l.default_thread = kMain; l.idle_thread = kIdle;
    l.alarm_queue_r13_offset = 0x6B48;
    RuntimeGuestOs::install(l);
    Memory::Write32(0x800000E4, kMain); Memory::Write32(0x800000D4, kMain);
    Memory::Write32(0x800000DC, kMain); Memory::Write32(0x800000E0, kMain);
    Memory::Write16(kMain + 0x2C8, 2); Memory::Write32(kMain + 0x2D0, 16); Memory::Write32(kMain + 0x2D4, 16);
    CpuContext& c = GetPersistentCpuContext();
    CpuContextScope scope(&c);
    c.gpr[13] = kR13;
    Fiber::GuestFiberManager::Initialize();
    Fiber::GuestFiberManager::RegisterMainThreadAsFiber(kMain, &c);

    Call(OSCreateThread_HLE_801a9e84, kLoader, kLoaderFn, 0, 0x80150000, 0x4000, 15, 0);
    Call(OSCreateThread_HLE_801a9e84, kSave, kSaveFn, 0, 0x80160000, 0x4000, 15, 0);
    Call(OSResumeThread_HLE_801aa58c, kSave);

    // The save loader returns 20 ms from now; the main thread sleeps 50.
    const auto t0 = std::chrono::steady_clock::now();
    SleepMs(0x80130200, 50);
    const long slept = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    const uint32_t cur = Current(), suspend = R(kMain + 0x2CC), saveState = Memory::Read16(kSave + 0x2C8);
    std::printf("main slept %ld ms (asked 50), current thread %08X, its suspend count %u; save thread state %u exit %u\n",
                slept, cur, suspend, saveState, R(kSave + 0x2D8));

    // Then the loader has kChunks to read while main runs 16 ms frames.
    Call(OSResumeThread_HLE_801aa58c, kLoader);
    int frame = 0;
    for (; frame < 60 && g_loaded < kChunks; ++frame) {
        const auto f0 = std::chrono::steady_clock::now();
        SleepMs(0x80130200, 16);
        while (std::chrono::steady_clock::now() - f0 < std::chrono::milliseconds(16)) {}  // 0x80716A60 spins the rest
    }
    std::printf("loader: %d of %d chunks after %d frames\n", g_loaded, kChunks, frame);

    // A thread per read, 500 times, each on the OSThread of the one before and
    // above main's priority or below it in turn.
    constexpr int kReads = 500;
    int lost = 0;
    const long rss = Rss();
    for (int i = 0; i < kReads && lost == 0; ++i) {
        Call(OSCreateThread_HLE_801a9e84, kRead, kReadFn, 0, 0x80170000, 0x4000, i % 2 ? 15 : 17, i % 5 == 0);
        Call(OSResumeThread_HLE_801aa58c, kRead);
        int waits = 0;
        while (g_reads <= i && ++waits < 1000) SleepMs(0x80130200, 1);
        if (g_reads != i + 1 || Current() != kMain || R(kMain + 0x2CC) != 0) ++lost;
        SleepMs(0x80130200, 1);  // the last of it, for a thread below main
        if (i % 5 != 0) Call(OSDetachThread_HLE_801aa4ec, kRead);
    }
    const long grown = Rss() - rss;
    std::printf("reads: %d of %d, main thread lost %d times, %ld MB more memory\n", g_reads, kReads, lost, grown);

    const bool ok = lost == 0 && g_reads == kReads && grown < 40 && slept >= 50 && cur == kMain && suspend == 0 && saveState == 8 && g_loaded == kChunks;
    std::puts(ok ? "PASS" : "FAIL");
    std::fflush(stdout);
    std::_Exit(ok ? 0 : 1);
}
