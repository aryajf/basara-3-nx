// Sengoku Basara 3 Utage (S3HJ08): rumble. The game asks for it through the Wii
// Remote's motor, which the runtime does not emulate: WPADInit is a native, so
// the SDK's "motor enabled" byte is never set and the game's vibration class
// (0x807EC1F4) is told no. Both calls are answered here, on the Switch
// controller of the same channel, at the strength chosen in the port's menus.
// The game also asks only for a Remote with a Nunchuk; the port's pads are
// Classic Controllers, so that test is widened (see the last function).
#include "abi_bridge.h"
#include "hle_stubs.h"
#include "memory.h"
#include "native_input.h"

#include "basara3_frontend.inc"

#include <atomic>
#include <cstdint>
#include <cstdio>

void SwitchBootLogExternal(const char* text) noexcept;  // (app/main.cpp) boot.log

namespace {
std::atomic<bool> g_motor[4];  // what the game last asked of each channel

void Apply(int channel) {
    const bool on = g_motor[channel] && b3::g_settings.rumble;
    const float strength = on ? b3::g_settings.rumblePercent / 100.0f : 0.0f;
    dol::input::rumble(channel, strength, strength);
}
}  // namespace

// the player changed a setting: motors already running follow at once
void b3::RumbleRefresh() {
    for (int channel = 0; channel < 4; ++channel) {
        Apply(channel);
    }
}

// WPADControlMotor(chan, command): 1 starts the motor, 0 stops it
extern "C" void Basara3_WPADControlMotor(uint32_t chan, uint32_t command) {
    if (chan < 4) {
        g_motor[chan] = command == 1;
        Apply(static_cast<int>(chan));
    }
}
PPC_NATIVE_OVERRIDE_VOID(805D7510, Basara3_WPADControlMotor, (uint32_t chan, uint32_t command), (chan, command));

// WPADIsMotorEnabled: yes; the player's switch is applied above
extern "C" int32_t Basara3_WPADIsMotorEnabled() { return 1; }
PPC_NATIVE_OVERRIDE(805D7620, Basara3_WPADIsMotorEnabled, int32_t, (), ());

// The pad's "play vibration number N" (0x800CF4C8): it looks the pattern up and
// hands it to the vibration queue (0x807EC434), but only if the channel's pad is
// a Remote with a Nunchuk (bit 2 of the type word; 4 is the Classic Controller).
extern "C" void Basara3_PadVibrate(uint32_t pad, uint32_t channel, uint32_t pattern) {
    constexpr uint32_t kPatterns = 0x80873C68u;  // three u16 each, the low bytes used
    constexpr uint32_t kQueue = 0x807EC434u;
    const uint32_t unit = pad + channel * 0x300u;
    const uint32_t type = Memory::Read32(unit + 0x28u);
    static bool said = false;  // once: without it a silent pad cannot be told from a game that never asks
    if (!said) {
        said = true;
        char line[96];
        std::snprintf(line, sizeof(line), "[rumble] game asks: pattern %u, channel %u, pad type %08x", pattern, channel, type);
        SwitchBootLogExternal(line);
    }
    if ((type & 0x6u) == 0) {
        return;
    }
    CpuContext* cpu = CurrentCpuContext();
    const uint32_t entry = kPatterns + pattern * 6u;
    cpu->gpr[3] = unit + 0x20u;
    cpu->gpr[4] = Memory::Read16(entry) & 0xFFu;
    cpu->gpr[5] = Memory::Read16(entry + 2) & 0xFFu;
    cpu->gpr[6] = Memory::Read16(entry + 4) & 0xFFu;
    InvokeIndirectCpu(kQueue, cpu);  // (the original ends in a plain branch to it)
}
PPC_NATIVE_OVERRIDE_VOID(800CF4C8, Basara3_PadVibrate, (uint32_t pad, uint32_t channel, uint32_t pattern), (pad, channel, pattern));
