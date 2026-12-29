// The host memory behind Lean::At and Lean::OnStack (guest_lean.h). Included
// once: by native/basara3_lean.cpp, and by the test.
namespace Lean {

uintptr_t g_base = 0, g_lockedBase = 0;

// One block for all of the window, MEM1 at its start and MEM2 256 MiB on. The
// spare at both ends is for displacements that leave the window.
inline constexpr size_t kMem2Offset = 0x10000000u, kSpare = 0x10000u;
inline constexpr size_t kArenaSize = kSpare + kWindowSize + kSpare;

// Takes the place of MEM1 from the toolkit's tables, and looks whether MEM2 is
// where the shards count on it. Returns the megabytes of MEM2; 0: it is not,
// or the locked cache has no place.
uint32_t FindMemory() {
    const auto place = [](uint32_t page) {
        const auto& entry = MemoryInline::g_pageTable[page];
        return entry.base == nullptr || entry.limit != MemoryInline::kPageSize
                   ? uintptr_t{0}
                   : reinterpret_cast<uintptr_t>(entry.base) - (static_cast<uintptr_t>(page) << MemoryInline::kPageShift);
    };
    constexpr uint32_t kMem1 = kWindow >> MemoryInline::kPageShift, kMem2 = kMem1 + 0x100u;
    const uintptr_t base = place(kMem1);
    if (base == 0) return 0;
    for (uint32_t page = 1; page < 24; ++page) {
        if (place(kMem1 + page) != base) return 0;
    }
    uint32_t mem2 = 0;
    while (mem2 < 0x100u && place(kMem2 + mem2) == base) ++mem2;
    g_lockedBase = place(kLocked >> MemoryInline::kPageShift);  // (the toolkit backs all of its page)
    if (g_lockedBase == 0) return 0;
    g_base = base;
    return mem2;
}

}  // namespace Lean
