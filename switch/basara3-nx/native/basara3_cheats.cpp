// Sengoku Basara 3 Utage (S3HJ08): the cheats of the port's menus, all off
// unless the player turns them on. For the players only, never for an ally or
// an enemy. Where things lie was found from the community's Gecko codes for this
// disc (WiiRd forum, topic 9022) and read in the DOL:
//   game manager   [0x808F3498]; +0x230 + 4 * player: that player's status
//   status         +0x1C0 its body, +0x204 health, +0x208 its most (-1: dead),
//                  +0x220 Basara gauge, +0x224 its most
//   body           +0x8B0 its status, +0x14A0 Sengoku Drive gauge, 10000 when full
// Two of the game's functions are wrapped at link time (link_libraries.txt), so
// the translated code itself stays as it is; every caller is in another shard.
#include "abi_bridge.h"
#include "memory.h"

#include "basara3_frontend.inc"

#include <atomic>
#include <bit>
#include <cstdint>
#include <cstdio>

void SwitchBootLogExternal(const char* text) noexcept;  // (app/main.cpp) boot.log

namespace {

using b3::g_settings;

constexpr uint32_t kManager = 0x808F3498u;
constexpr int kPlayers = 2;
constexpr uint32_t kDriveFull = 10000;

struct Player {
    uint32_t status = 0, body = 0;
};

// Nobody there, or half made (between two stages): both nothing.
Player Find(int index) {
    const uint32_t manager = Memory::Read32(kManager);
    if (manager == 0 || !Memory::Contains(manager + 0x230u, 4 * kPlayers)) {
        return {};
    }
    const uint32_t status = Memory::Read32(manager + 0x230u + 4u * index);
    if (status == 0 || !Memory::Contains(status, 0x280)) {
        return {};
    }
    const uint32_t body = Memory::Read32(status + 0x1C0u);
    if (body == 0 || !Memory::Contains(body, 0x14A4) || Memory::Read32(body + 0x8B0u) != status) {
        return {};
    }
    return {status, body};
}

bool IsPlayer(uint32_t body) {
    for (int i = 0; i < kPlayers; ++i) {
        if (body != 0 && Find(i).body == body) {
            return true;
        }
    }
    return false;
}

// A gauge in use runs down to nothing, and the move ends there: filled up all
// the time it would never end. So: only once it has stopped falling a while.
struct Gauge {
    int32_t last = 0;
    int still = 0;

    void fill(uint32_t at, int32_t most) {
        const auto now = static_cast<int32_t>(Memory::Read32(at));
        still = now < last ? 0 : still + 1;
        last = now;
        if (still >= 60 && now >= 0 && now < most) {
            Memory::Write32(at, static_cast<uint32_t>(most));
            last = most;
        }
    }
};

void Report(int& left, const char* what, uint32_t a, uint32_t b) {
    if (left > 0) {
        --left;
        char line[120];
        std::snprintf(line, sizeof(line), "[cheat] %s: %u -> %u", what, a, b);
        SwitchBootLogExternal(line);
    }
}

}  // namespace

// Once a pad read, on the game's thread.
void b3::CheatsApply() {
    const bool health = g_settings.cheatHealth, basara = g_settings.cheatBasara, drive = g_settings.cheatDrive;
    if (!health && !basara && !drive) {
        return;
    }
    static Gauge basaraGauge[kPlayers], driveGauge[kPlayers];
    static int says = 3;
    for (int i = 0; i < kPlayers; ++i) {
        const Player player = Find(i);
        if (player.status == 0) {
            basaraGauge[i] = driveGauge[i] = {};
            continue;
        }
        if (health) {
            const auto now = static_cast<int32_t>(Memory::Read32(player.status + 0x204u));
            const auto most = static_cast<int32_t>(Memory::Read32(player.status + 0x208u));
            if (now > 0 && now < most) {  // (0 and -1: falling, or a scene's doing)
                Memory::Write32(player.status + 0x204u, static_cast<uint32_t>(most));
                Report(says, "health", static_cast<uint32_t>(now), static_cast<uint32_t>(most));
            }
        }
        if (basara) {
            basaraGauge[i].fill(player.status + 0x220u, static_cast<int32_t>(Memory::Read32(player.status + 0x224u)));
        }
        if (drive) {
            driveGauge[i].fill(player.body + 0x14A0u, kDriveFull);
        }
    }
}

// Damage arrives: (body hit, what hit it). In the second, +4 is how much, a
// float; +0x20 and +0x24 who it came from. Only the amount is changed, so what
// may not die yet, or only half way, still follows the game's own rules.
extern "C" void __real_func_801291C0(CpuContext* ctx);
extern "C" void __wrap_func_801291C0(CpuContext* ctx) {
    const bool health = g_settings.cheatHealth, oneHit = g_settings.cheatOneHit;
    const uint32_t hit = ctx->gpr[4];
    if ((!health && !oneHit) || !Memory::Contains(hit, 0x28)) {
        __real_func_801291C0(ctx);
        return;
    }
    const uint32_t before = Memory::Read32(hit + 4);
    const float amount = std::bit_cast<float>(before);
    float now = amount;
    if (amount > 0) {
        static int saysOwn = 3, saysOther = 3;
        if (IsPlayer(ctx->gpr[3])) {
            if (health) {
                now = 0;
                Report(saysOwn, "damage to a player", static_cast<uint32_t>(amount), 0);
            }
        } else if (oneHit && (IsPlayer(Memory::Read32(hit + 0x20)) || IsPlayer(Memory::Read32(hit + 0x24)))) {
            now = 1000000;
            Report(saysOther, "damage by a player", static_cast<uint32_t>(amount), 1000000);
        }
    }
    if (now == amount) {
        __real_func_801291C0(ctx);
        return;
    }
    Memory::Write32(hit + 4, std::bit_cast<uint32_t>(now));
    __real_func_801291C0(ctx);
    Memory::Write32(hit + 4, before);
}

// Money goes into the save: (manager, how much, counted as earned). The game
// itself stops at 9,999,999.
extern "C" void __real_func_800F1E98(CpuContext* ctx);
extern "C" void __wrap_func_800F1E98(CpuContext* ctx) {
    const auto amount = static_cast<int32_t>(ctx->gpr[4]);
    if (g_settings.cheatMoney && ctx->gpr[5] != 0 && amount > 0 && amount < 10000000) {
        static int says = 3;
        Report(says, "money", static_cast<uint32_t>(amount), static_cast<uint32_t>(amount * 10));
        ctx->gpr[4] = static_cast<uint32_t>(amount * 10);
    }
    __real_func_800F1E98(ctx);
}
