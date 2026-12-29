// The picture's resolution, by what the GPU manages: which step of kSteps to
// draw at, asked once per 60 frames. Portable (tools/tests/frontend checks it).
//
// Down when the GPU itself is what frames wait for (menus and character select,
// 10-23 ms of every frame): at once and three steps when the wait is long, one
// step after two slow blocks when it is short. Back up a step at a time, with
// room for a while - but not soon after a step down: runs 20-24 went up in the
// middle of a menu, or just before one, and every time it was a second or two
// of stutter. A frame waits some 0.4 ms for the GPU however little it does.
#pragma once
#include <algorithm>
#include <cstdint>

namespace b3res {
constexpr uint32_t kSteps[] = {1000, 875, 750, 667, 583, 500};  // thousandths of the screen
constexpr int kStepCount = static_cast<int>(sizeof(kSteps) / sizeof(kSteps[0]));
constexpr int kPatience = 8;                       // blocks of room before a step up
constexpr int kFirstHold = 45, kLongestHold = 180;  // blocks without one after a step down

struct Chooser {
    int step = 0;
    int bound = 0, room = 0, hold = 0, nextHold = kFirstHold;

    // the new step; lowest: the last one allowed (never under the Wii's own 480 lines)
    int block(uint32_t frameUs, uint32_t waitUs, int lowest) {
        if (hold > 0) --hold;
        if (waitUs > 1800 && frameUs > 17200) {
            room = 0;
            const bool far = waitUs > 6000;
            if ((++bound >= 2 || far) && step < lowest) {
                step = std::min(step + (far ? 3 : 1), lowest);
                bound = 0;
                hold = nextHold;
                nextHold = std::min(nextHold * 2, kLongestHold);
            }
        } else {
            bound = 0;
            room = waitUs < 900 ? room + 1 : 0;
            if (room >= kPatience && hold == 0 && step > 0) {
                --step;
                room = 0;
            }
        }
        return step;
    }
};
}  // namespace b3res
