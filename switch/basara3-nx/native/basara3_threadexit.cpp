// Sengoku Basara 3 Utage (S3HJ08): a thread whose function returns ends in
// OSExitThread (runs 8 and 11, docs/STATUS.md).
//
// On the console a thread's function returns into OSExitThread, which marks it
// finished and has the scheduler pick the next thread. The runtime ended it by
// switching to the scheduler fiber instead - and that is the main thread's own
// fiber. So whenever one of MT Framework's threads finished (cThread's entry,
// 0x8068B7E8, returns), the main thread woke in the middle of whatever wait it
// was in, with no current thread set (0x800000E4 = 0): OSLockMutex,
// OSSleepTicks and SelectThread all did nothing, the loader starved, and the
// wait it had left kept its suspension for good. Every asynchronous NAND and
// disc read (0x807EECC0, 0x80661DC4) runs on such a short-lived thread, so the
// loading screen never ended. tools/tests/thread-return shows it on a PC.
#include "ppc_runtime.h"

#include <cstdint>

extern "C" void OSExitThread_HLE_801aa0f0(CpuContext* ctx);

// (patch 0009) r3 still holds the function's result, the thread's exit value.
extern "C" void WiinxThreadReturned(CpuContext* cpu, uint32_t) {
    OSExitThread_HLE_801aa0f0(cpu);
}
