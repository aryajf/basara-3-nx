// Sengoku Basara 3 Utage: what a profiling build (tools/build-basara3.sh
// --profile-build) asks of the gcov runtime, and no more. Its counters are read
// from outside, by the PC harness (`profile` in tools/tests/pc-run/pcrun.cpp),
// so nothing here writes files. An ordinary build refers to none of this and
// the linker drops it.
#include <cstdint>

struct gcov_info;

extern "C" {
gcov_info* basara3_gcov_list[256];
uint32_t basara3_gcov_count = 0;
int64_t __gcov_time_profiler_counter = 0;

void __gcov_init(gcov_info* info) {
    if (basara3_gcov_count < 256) basara3_gcov_list[basara3_gcov_count++] = info;
}
void __gcov_exit() {}
void __gcov_merge_add(int64_t*, uint32_t) {}
void __gcov_merge_time_profile(int64_t*, uint32_t) {}
}
