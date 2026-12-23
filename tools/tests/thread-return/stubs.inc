// What the scheduler links to outside itself; nothing here runs in the test
// except the no-op polls.
#include "ppc_runtime.h"
#include "system_bridge.h"
void Audio_HLE_Poll(CpuContext*) {}
bool Network_HLE_ProcessCompletions(CpuContext*) { return false; }
bool NandProcessPendingCallbacks(CpuContext*, int) { return false; }
bool DVD_HLE_ProcessCompletions(CpuContext*) { return false; }
extern "C" uint32_t PPC_Cntlzw(uint32_t v) { return v ? __builtin_clz(v) : 32; }
extern "C" uint32_t PPC_Mftb() { return 0; }
extern "C" uint32_t PPC_Mftbu() { return 0; }
extern "C" void DumpHostStackTraceForRuntimeHelper() {}
void MarkFatalErrorReported() {}
void SetRuntimeExitCode(int) {}
void ShowRuntimeFatalPopup(std::string_view a, std::string_view b) noexcept {
    std::printf("FATAL %.*s: %.*s\n", int(a.size()), a.data(), int(b.size()), b.data());
}
namespace RuntimeCrash {
void WriteCrashArtifacts(std::string_view, std::string_view, const uint32_t*) noexcept {}
void FatalMissingGuestTarget(uint32_t t, CpuContext*) noexcept { std::printf("MISSING %08X\n", t); std::abort(); }
}
namespace RuntimeGuestGlobals { uint32_t find(std::string_view) noexcept { return 0; } }
namespace NativeBindings {
static const Binding kTable[] = {{0x801AA0F0u, 0x805C2DF0u}};  // not the reference game
const Binding* Table() noexcept { return kTable; }
std::size_t TableSize() noexcept { return 1; }
}
namespace RecompMod { std::atomic<uint8_t> g_executableWriteGuardPages[kExecutableWriteGuardPageCount]; }
void TranslatedFunctionRegistry::Register(TranslatedFunctionInfo) {}
