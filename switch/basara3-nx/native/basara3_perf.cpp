// Sengoku Basara 3 Utage (S3HJ08): what makes it fast enough, and the camera
// (run 12, docs/STATUS.md). The toolkit asks these questions through weak hooks
// that basara2-nx answers from its menu; this game has no menu, so the answers
// are here, and until build 13 there were none - every speedup was off.
// The console's clocks are not touched: the player sets them (Horizon-OC).
#if defined(__SWITCH__)

#include <switch.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "basara3_frontend.inc"

void SwitchBootLogExternal(const char* text) noexcept;  // (app/main.cpp) boot.log

// (gx_native_switch.cpp: the same fields in the same order)
struct WiinxRenderStats {
    uint32_t periodUs, frames, renderBusyUs, gpuDrawsUs, drawDoneWaitUs, frameWaitUs, draws, batches;
    uint32_t efbWidth, efbHeight, presents, acquireWaitUs, gpuWaitUs, skipped;
};

// ---------- the renderer's options
//
// 0x002000 draws sent to the GPU by a thread of their own (core 1)
// 0x100000 textures that never change checked whole every eighth frame
// 0x200000 the TEV's fast shaders: half the GPU work per pixel, same colours
// 0x400000 models kept in GPU memory as converted, compared with the game's own
//          data every frame (run 15: 120,000 vertices a frame were read again)
// (not 0x100, the older fast texture checks: movies would show old frames)
//
// The last one froze the console the first time it was used (run 17). So a run
// that ends within ten seconds of its start switches it off for this build:
// the next launch plays without it, and says so in boot.log.
namespace {
constexpr char kKeptTrying[] = "sdmc:/switch/basara3-nx/logs/kept.trying";
constexpr char kKeptOff[] = "sdmc:/switch/basara3-nx/logs/kept.off";
constexpr char kThisBuild[] = __DATE__ " " __TIME__;
std::atomic<uint32_t> g_keptBlocks{0};  // since the first one drawn: blocks of 60 frames, from 1

bool NamesThisBuild(const char* path) {
    FILE* f = std::fopen(path, "r");
    if (f == nullptr) {
        return false;
    }
    char text[64] = {};
    const size_t n = std::fread(text, 1, sizeof(text) - 1, f);
    std::fclose(f);
    return n == sizeof(kThisBuild) - 1 && std::strcmp(text, kThisBuild) == 0;
}

void WriteThisBuild(const char* path) {
    if (FILE* f = std::fopen(path, "w")) {
        std::fputs(kThisBuild, f);
        std::fclose(f);
    }
}

bool KeptAllowed() {
    static const bool allowed = [] {
        if (NamesThisBuild(kKeptTrying)) {
            WriteThisBuild(kKeptOff);
        }
        std::remove(kKeptTrying);
        if (!NamesThisBuild(kKeptOff)) {
            return true;
        }
        SwitchBootLogExternal("[perf] kept models OFF: a run of this build ended right after they were first drawn");
        return false;
    }();
    return allowed;
}
}  // namespace

extern "C" uint32_t WiinxPortMenuGraphicsOptions() {
    return 0x002000u | 0x100000u | 0x200000u | 0x800000u | (KeptAllowed() ? 0x400000u : 0u);
}

// the next frame's GX commands written out (logs/gx_trace_<frame>.txt): asked for
// by the PC run's `trace` (tools/tests/pc-run/), which finds it by its name
extern "C" {
std::atomic<uint32_t> b3_trace_next{0};
}
extern "C" bool WiinxPortMenuGxTraceRequested() {
    return b3_trace_next.load(std::memory_order_relaxed) != 0 && b3_trace_next.exchange(0) != 0;
}

// on the render thread, before the first of them is drawn
extern "C" void WiinxKeptRunsStarted() {
    WriteThisBuild(kKeptTrying);
    g_keptBlocks.store(1, std::memory_order_relaxed);
    SwitchBootLogExternal("[perf] kept models: the first one drawn");
}

// boot.log is written by a thread of its own (a commit to the card held the
// game's thread at every button press)
extern "C" bool WiinxLogInBackground() { return true; }

// (The camera's direction, the frame counter and the resolutions are the player's
// settings: basara3_frontend.cpp.)

namespace {

// ---------- the resolution, by what the GPU manages
//
// Only when the GPU itself is what frames wait for (character select, run 12:
// 23 ms of every frame): a step smaller at a time, never under the Wii's own 480
// lines, and back up once it has had room for a while. The EFB is allocated once
// at full size, so a step costs nothing. All of it on the render thread.
constexpr uint32_t kSteps[] = {1000, 875, 750, 667, 583, 500};  // thousandths of the screen
constexpr int kStepCount = static_cast<int>(sizeof(kSteps) / sizeof(kSteps[0]));
int g_step = 0, g_lowest = kStepCount - 1;

void ChooseResolution(const WiinxRenderStats& s) {
    // Run 13: a loading screen's one long wait took a step each time, and none
    // was ever given back - a frame waits for the GPU for some 0.4 ms however
    // little it has to do, which was over the limit for "room". So: three slow
    // seconds in a row before a step down (two since run 18), and 0.9 ms counts as no wait at all.
    static int bound = 0, room = 0, sinceRaise = 1000, patience = 8;
    const uint32_t frame = s.periodUs / s.frames, wait = s.gpuWaitUs / s.frames;
    ++sinceRaise;
    const int before = g_step;
    if (wait > 1800 && frame > 17200) {
        room = 0;
        // (two slow blocks; two steps at once when the wait is long: the menus
        // took seconds to come down, run 18)
        if (++bound >= 2 && g_step < g_lowest) {
            // (raised too soon: longer before the next try)
            if (sinceRaise <= 6) {
                patience = std::min(patience * 2, 128);
            }
            g_step = std::min(g_step + (wait > 6000 ? 2 : 1), g_lowest);
            bound = 0;
        }
    } else {
        bound = 0;
        room = wait < 900 ? room + 1 : 0;
        if (room >= patience && g_step > 0) {
            --g_step;
            room = 0;
            sinceRaise = 0;
        }
    }
    static uint32_t logged = 0;
    if (g_step != before && logged++ < 60) {
        char text[160];
        std::snprintf(text, sizeof(text), "[perf] resolution %u%% -> %u%% (frame %u us, GPU waited for %u us, %ux%u)",
                      kSteps[before] / 10, kSteps[g_step] / 10, frame, wait, s.efbWidth, s.efbHeight);
        SwitchBootLogExternal(text);
    }
}

// ---------- the profiler: where the game's thread spends its time
//
// Temporary, while frames are still slow: ten seconds of samples
// (logs/pcsamples*.bin, read with tools/analysis/pcprof.py and this build's ELF)
// whenever frames have been slow for a few seconds, at most three times, two
// minutes apart - the sampling itself takes a few percent.
constexpr uint64_t kProfileMs = 10000, kProfileGapMs = 120000;
constexpr int kProfiles = 3;
std::atomic<uint64_t> g_profileUntil{0};

uint64_t NowMs() { return armTicksToNs(armGetSystemTick()) / 1000000u; }

// ---------- the clock the player chose, measured: a run's frame rate says little
// without it. A chain of additions takes one cycle each; the shortest of a few
// tries is the one nothing interrupted (some 60 us in all).
uint32_t MeasureCpuMhz() {
    constexpr uint64_t kTurns = 1000, kPerTurn = 16;
    uint64_t best = ~uint64_t{0};
    for (int attempt = 0; attempt < 4; ++attempt) {
        uint64_t turns = kTurns, x = 0;
        const uint64_t begin = armGetSystemTick();
        __asm__ volatile(
            "1:\n"
            ".rept 16\n"
            "add %1, %1, #1\n"
            ".endr\n"
            "subs %0, %0, #1\n"
            "b.ne 1b\n"
            : "+r"(turns), "+r"(x)
            :
            : "cc");
        best = std::min(best, armGetSystemTick() - begin);
    }
    const uint64_t ns = armTicksToNs(best);
    return ns == 0 ? 0 : static_cast<uint32_t>(kTurns * kPerTurn * 1000 / ns);
}

// When it changes by more than the measurement's own spread, and every minute.
void LogClock(const WiinxRenderStats& s) {
    static uint32_t last = 0, count = 0;
    const uint32_t mhz = MeasureCpuMhz();
    const uint32_t apart = mhz > last ? mhz - last : last - mhz;
    if (count++ % 60 != 0 && apart < 60) {
        return;
    }
    last = mhz;
    char text[160];
    std::snprintf(text, sizeof(text), "[perf] CPU %u MHz; %u us a frame, %u strips a frame, GPU waited for %u us", mhz,
                  s.periodUs / s.frames, s.draws / s.frames, s.gpuWaitUs / s.frames);
    SwitchBootLogExternal(text);
}

void ChooseProfile(const WiinxRenderStats& s) {
    static int slow = 0, taken = 0;
    static uint64_t next = 0;
    slow = s.periodUs / s.frames > 18200 ? slow + 1 : 0;
    const uint64_t now = NowMs();
    if (slow < 3 || taken >= kProfiles || now < next) {
        return;
    }
    ++taken;
    next = now + kProfileMs + kProfileGapMs;
    g_profileUntil.store(now + kProfileMs, std::memory_order_relaxed);
    char text[160];
    std::snprintf(text, sizeof(text), "[perf] profile %d: %u us a frame, %u strips and %u GPU draws a frame", taken,
                  s.periodUs / s.frames, s.draws / s.frames, s.batches / s.frames);
    SwitchBootLogExternal(text);
}

}  // namespace

// every 60 frames, on the render thread
extern "C" void WiinxPortMenuRenderStats(const WiinxRenderStats* stats) {
    if (g_keptBlocks.load(std::memory_order_relaxed) != 0 && g_keptBlocks.fetch_add(1) == 10) {
        std::remove(kKeptTrying);  // (ten blocks of 60 frames: they work here)
    }
    if (stats->frames != 0 && stats->periodUs != 0) {
        ChooseResolution(*stats);
        ChooseProfile(*stats);
        LogClock(*stats);
    }
}

// at each frame's start, on the render thread
extern "C" bool WiinxPortMenuEfbSize(uint32_t screenWidth, uint32_t screenHeight, uint32_t* width, uint32_t* height) {
    // the player's choice for this screen, and the steps down from there
    const int chosen = screenHeight > 720 ? b3::g_settings.dockedLines.load(std::memory_order_relaxed)
                                          : b3::g_settings.handheldLines.load(std::memory_order_relaxed);
    const uint32_t lines = std::min<uint32_t>(static_cast<uint32_t>(std::max(chosen, 480)), screenHeight);
    int lowest = 0;
    while (lowest + 1 < kStepCount && lines * kSteps[lowest + 1] / 1000 >= 480) {
        ++lowest;
    }
    g_lowest = lowest;
    if (!b3::g_settings.dynamicResolution.load(std::memory_order_relaxed)) {
        g_step = 0;
    }
    g_step = std::min(g_step, lowest);
    if (g_step == 0 && lines == screenHeight) {
        return false;  // (the screen's own size)
    }
    const uint32_t across = screenWidth * lines / screenHeight;
    *width = (across * kSteps[g_step] / 1000 + 4) & ~7u;
    *height = (lines * kSteps[g_step] / 1000 + 1) & ~1u;
    return true;
}

// once a second, on the watchdog's thread
extern "C" bool WiinxProfilerActive() { return NowMs() < g_profileUntil.load(std::memory_order_relaxed); }

#endif
