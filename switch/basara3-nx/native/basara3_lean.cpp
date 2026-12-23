// Sengoku Basara 3 Utage: the run-time half of lean/guest_lean.h (run 14,
// docs/STATUS.md): the table that takes a call through a pointer to translated
// code, and a start-up check of what the leaner accesses take for granted.
#include "abi_bridge.h"
#include "memory_access.h"

#include "lean/guest_lean.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>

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

// Accesses to MEM1 through r1 or a known address have no test (guest_lean.h):
// all of it has to be mapped, in one piece, on the short way. Called once guest
// memory exists (basara3_boot.cpp).
void Basara3CheckLeanMemory() {
    // (the last megabyte, 0x817, is on the checked way by the toolkit's rule: an
    // access running off the end of a mapping must be caught. It is backed all the
    // same, in the same piece, so the short forms reach it.)
    const uintptr_t first = Lean::kMapped[0x800];
    bool whole = first != 0;
    for (uint32_t page = 0x801; page < 0x817; ++page) whole = whole && Lean::kMapped[page] == first;
    if (!whole) {
        SwitchBootLogExternal("[lean] MEM1 is not one mapped piece: the translated code's short accesses cannot work");
        std::abort();
    }
    // (thread stacks can be in MEM2 as well; its last page belongs to IOS)
    uint32_t mem2 = 0;
    while (mem2 < 0x40 && Lean::kMapped[0x900 + mem2] != 0) ++mem2;
    char line[96];
    std::snprintf(line, sizeof(line), "[lean] MEM1 whole, MEM2 %u MB on the short way", mem2);
    SwitchBootLogExternal(line);
}
