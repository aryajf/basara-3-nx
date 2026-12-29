// Sengoku Basara 3 Utage: the run-time half of lean/guest_lean.h (run 14,
// docs/STATUS.md): the table that takes a call through a pointer to translated
// code, and the host memory the leaner accesses count on.
#include "abi_bridge.h"
#include "memory_access.h"

#include "lean/guest_lean.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <malloc.h>

#include "lean/guest_map.inc"

void SwitchBootLogExternal(const char* text) noexcept;

namespace Lean {

CallEntry g_calls[kCallEntries] = {{1, nullptr}};  // (slot 0 is empty for target 0 too)

// A target not in its slot. Only translated code entered from the running
// register file and with nothing to restore afterwards is remembered: such a
// call is a plain branch. The rest keeps the ordinary dispatch, every time.
void IndirectCallMiss(uint32_t target, CpuContext* ctx) {
    if (ctx != nullptr && TryGetCpuContext() == ctx) {
        const auto* record = TranslatedFunctionRegistry::FindRawByAddressPtr(target);
        if (record && record->entry && !record->preserveNonvolatileGprs) {
            const auto entry = record->entry;
            if (record->nonvolatileFprWriteMask == 0) {
                CallEntry& slot = CallSlot(target);
                slot.entry = entry;
                slot.target = target;
                entry(ctx);
                return;
            }
            PpcNonvolatileFprGuard guard(ctx, record->nonvolatileFprWriteMask);
            entry(ctx);
            return;
        }
    }
    InvokeIndirectCpu(target, ctx);
}

}  // namespace Lean

// The toolkit asks for MEM1 and MEM2 one by one (guest_flat_memory.cpp, 64 KiB
// aligned, whichever comes first); both come out of one block that covers the
// 512 MiB of cached addresses (link_libraries.txt wraps the call). What the
// game does not have of it, 360 MiB, stays unused: the heap is 3 GB.
extern "C" void* __real_aligned_alloc(size_t alignment, size_t size);
extern "C" void* __wrap_aligned_alloc(size_t alignment, size_t size) {
    static uint8_t* window = nullptr;
    const bool mem1 = size == Memory::kMem1Size, mem2 = size == Memory::kMem2Size;
    if (alignment != 0x10000u || !(mem1 || mem2)) return __real_aligned_alloc(alignment, size);
    if (window == nullptr) {
        auto* arena = static_cast<uint8_t*>(__real_aligned_alloc(alignment, Lean::kArenaSize));
        if (arena == nullptr) return nullptr;
        std::memset(arena, 0, Lean::kArenaSize);  // (the heap's memory has been used before)
        window = arena + Lean::kSpare;
    }
    return window + (mem1 ? 0 : Lean::kMem2Offset);
}

// Accesses through the short forms have no other proof (guest_lean.h): MEM1 and
// MEM2 have to be in that block. Called once guest memory exists (basara3_boot.cpp).
void Basara3CheckLeanMemory() {
    const uint32_t mem2 = Lean::FindMemory();
    if (mem2 == 0) {
        SwitchBootLogExternal("[lean] MEM1 and MEM2 are not 256 MB apart, or no locked cache: the translated code cannot work");
        std::abort();
    }
    const struct mallinfo heap = mallinfo();
    char line[128];
    std::snprintf(line, sizeof(line), "[lean] MEM1 whole, MEM2 %u MB on the short way; heap %zu MB in use",
                  mem2, static_cast<size_t>(heap.uordblks) >> 20);
    SwitchBootLogExternal(line);
}
