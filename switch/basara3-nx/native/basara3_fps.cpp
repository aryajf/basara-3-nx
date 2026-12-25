// Sengoku Basara 3 Utage (S3HJ08): the port's frame rate lock. MT Framework
// paces and scales the game by a rate the scene asks for - 60 in menus and
// one-player stages, 30 for two players and story cutscenes (docs/FACTS.md) -
// through sGame::setFrameRate (0x800EA524), applied once a frame. The lock puts
// the player's number in the game's place, so speed stays right: movement is
// scaled by the frame time either way. Off, the game's own requests go through.
// Automatic: its 60 becomes an even 30 while a scene is too heavy (AutoRate).
#include "hle_stubs.h"
#include "memory.h"

#include "basara3_frontend.inc"
#include "basara3_quick.inc"

#include <switch.h>

#include <bit>
#include <cstdint>
#include <cstdio>

void SwitchBootLogExternal(const char* text) noexcept;

namespace {
constexpr uint32_t kGamePtr = 0x808FA520u - 0x7088u;  // sGame (r13 - 28808)
constexpr uint32_t kAsked = 0x38, kRate = 0x3C;       // a request is waiting; how many fps
float g_wish = 60.0f;                                 // (game thread) the game's last request
int g_applied = 0;                                    // (game thread) the lock last written
b3quick::AutoRate g_auto;                             // (game thread)

// the frames per second to hold now; 0: whatever the game asks for
int Lock() {
    const int lock = b3::g_settings.fpsLock;
    if (lock != b3quick::kFpsAuto) return lock;
    return g_auto.rate() == 30 && g_wish > 30.0f ? 30 : 0;
}

float Ms(u64 ticks) { return static_cast<float>(armTicksToNs(ticks)) / 1e6f; }

// Once a frame, on the game's thread: the time it took and the thread's share.
void Measure() {
    static u64 last = 0, lastWork = 0;
    static bool on = false;
    const u64 now = armGetSystemTick();
    u64 work = 0;
    if (R_FAILED(svcGetInfo(&work, InfoType_ThreadTickCount, CUR_THREAD_HANDLE, ~0ull))) work = 0;
    const bool use = b3::g_settings.fpsLock == b3quick::kFpsAuto && g_wish > 30.0f;
    if (use && on) {
        const int before = g_auto.rate();
        if (g_auto.frame(Ms(now - last), work > lastWork ? Ms(work - lastWork) : 0.0f) != before) {
            char line[64];
            std::snprintf(line, sizeof(line), "[fps] automatic: %d", g_auto.rate());
            SwitchBootLogExternal(line);
        }
    } else if (!use && b3::g_settings.fpsLock != b3quick::kFpsAuto) {
        g_auto.reset();
    }
    on = use;
    last = now;
    lastWork = work;
}

void Ask(uint32_t game, float fps) {
    Memory::Write32(game + kRate, std::bit_cast<uint32_t>(fps));
    Memory::Write8(game + kAsked, 1);
}
}  // namespace

// Once a pad read: scenes that never ask (the menus) are held too, and a change
// in the port's menu shows at once.
void b3::FpsApply() {
    Measure();
    const int lock = Lock();
    if (lock == 0 && g_applied == 0) {
        return;
    }
    const uint32_t game = Memory::Read32(kGamePtr);
    if (game == 0 || !Memory::Contains(game + kRate, 4)) {
        return;
    }
    Ask(game, lock != 0 ? static_cast<float>(lock) : g_wish);
    g_applied = lock;
}

// the game's own function, with the number swapped: false if another rate was
// already asked for this frame
extern "C" uint32_t Basara3_SetFrameRate(uint32_t game, double fps) {
    g_wish = static_cast<float>(fps);
    const int lock = Lock();
    const float rate = lock != 0 ? static_cast<float>(lock) : g_wish;
    if (Memory::Read8(game + kAsked) == 1) {
        return std::bit_cast<float>(Memory::Read32(game + kRate)) == rate ? 1u : 0u;
    }
    Ask(game, rate);
    return 1;
}
PPC_NATIVE_OVERRIDE(800EA524, Basara3_SetFrameRate, uint32_t, (uint32_t game, double fps), (game, fps));
