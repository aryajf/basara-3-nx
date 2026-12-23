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
// (not 0x100, the older fast texture checks: movies would show old frames)
extern "C" uint32_t WiinxPortMenuGraphicsOptions() { return 0x002000u | 0x100000u | 0x200000u; }

// (The camera's direction, the frame counter and the full-resolution choice are
// the start menu's settings: basara3_frontend.cpp.)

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
    // seconds in a row before a step down, and 0.9 ms counts as no wait at all.
    static int bound = 0, room = 0, sinceRaise = 1000, patience = 8;
    const uint32_t frame = s.periodUs / s.frames, wait = s.gpuWaitUs / s.frames;
    ++sinceRaise;
    const int before = g_step;
    if (wait > 1800 && frame > 17200) {
        room = 0;
        if (++bound >= 3 && g_step < g_lowest) {
            // (raised too soon: longer before the next try)
            if (sinceRaise <= 6) {
                patience = std::min(patience * 2, 128);
            }
            ++g_step;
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
// Temporary, for run 14: ten seconds of samples (logs/pcsamples*.bin, read with
// tools/analysis/pcprof.py and this build's ELF) whenever frames have been slow
// for a few seconds, at most six times, a minute apart.
constexpr uint64_t kProfileMs = 10000, kProfileGapMs = 60000;
constexpr int kProfiles = 6;
std::atomic<uint64_t> g_profileUntil{0};

uint64_t NowMs() { return armTicksToNs(armGetSystemTick()) / 1000000u; }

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
    if (stats->frames != 0 && stats->periodUs != 0) {
        ChooseResolution(*stats);
        ChooseProfile(*stats);
    }
}

// at each frame's start, on the render thread
extern "C" bool WiinxPortMenuEfbSize(uint32_t screenWidth, uint32_t screenHeight, uint32_t* width, uint32_t* height) {
    int lowest = 0;
    while (lowest + 1 < kStepCount && screenHeight * kSteps[lowest + 1] / 1000 >= 480) {
        ++lowest;
    }
    g_lowest = lowest;
    if (b3::g_settings.fullResolution) {
        g_step = 0;
    }
    g_step = std::min(g_step, lowest);
    if (g_step == 0) {
        return false;  // (the screen's own size)
    }
    *width = (screenWidth * kSteps[g_step] / 1000 + 4) & ~7u;
    *height = (screenHeight * kSteps[g_step] / 1000 + 1) & ~1u;
    return true;
}

// once a second, on the watchdog's thread
extern "C" bool WiinxProfilerActive() { return NowMs() < g_profileUntil.load(std::memory_order_relaxed); }

#endif
