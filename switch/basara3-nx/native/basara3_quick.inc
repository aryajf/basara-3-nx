// The menu over the running game (+ and - together): what it holds and how the
// buttons move it. Nothing of the console here, so it is tested on a PC too
// (tools/tests/frontend/). Buttons are libnx's HidNpadButton bits.
#pragma once

#include <cstdint>

namespace b3quick {

constexpr uint64_t kA = 1u << 0, kB = 1u << 1, kPlus = 1u << 10, kMinus = 1u << 11;
constexpr uint64_t kLeft = 1u << 12 | 1u << 16, kUp = 1u << 13 | 1u << 17, kRight = 1u << 14 | 1u << 18,
                   kDown = 1u << 15 | 1u << 19;  // (the cross and the left stick)
constexpr uint64_t kSticks = 0xFFull << 16;      // both sticks' directions
constexpr uint64_t kBoth = kPlus | kMinus;

// The heights to choose from, in lines: never under the Wii's own 480.
constexpr int kHandheld[] = {720, 630, 540, 480};
constexpr int kDocked[] = {1080, 900, 720, 540};
constexpr int kRumble[] = {100, 75, 50, 25};  // strength, percent
constexpr int kFpsAuto = 1;
constexpr int kFpsLock[] = {0, kFpsAuto, 30, 60};  // 0: not locked

// the choice `by` places after `now` (which may be none of them), round the ends
template <int N>
constexpr int Step(const int (&choices)[N], int now, int by) {
    int at = 0;
    for (int i = 0; i < N; ++i) {
        if (choices[i] == now) {
            at = i;
        }
    }
    return choices[(at + N + by) % N];
}

template <int N>
constexpr int Known(const int (&choices)[N], int value) {  // or the first
    return Step(choices, value, 0);
}

// Nobody presses two buttons in the same instant, and + alone opens the game's
// pause: either one alone reaches the game only after kWaitMs, and one let go
// sooner than that right after.
class PairFilter {
public:
    static constexpr uint64_t kWaitMs = 70, kTapMs = 60;

    uint64_t apply(uint64_t held, uint64_t now) {
        const uint64_t pair = held & kBoth, rest = held & ~kBoth;
        const uint64_t tap = now < tapUntil_ ? tap_ : 0;
        if (pair == kBoth) {
            blocked_ = true;
            waiting_ = passing_ = 0;
            tapUntil_ = 0;
            return rest;
        }
        if (pair == 0) {
            blocked_ = false;
            passing_ = 0;
            if (waiting_ != 0) {
                tap_ = waiting_;
                tapUntil_ = now + kTapMs;
                waiting_ = 0;
                return rest | tap_;
            }
            return rest | tap;
        }
        if (blocked_) {
            return rest;
        }
        if (passing_ != pair) {
            if (waiting_ != pair) {
                waiting_ = pair;
                since_ = now;
            }
            if (now - since_ < kWaitMs) {
                return rest | tap;
            }
            passing_ = pair;
            waiting_ = 0;
        }
        return held;
    }

private:
    uint64_t waiting_ = 0, passing_ = 0, since_ = 0, tap_ = 0, tapUntil_ = 0;
    bool blocked_ = false;
};

// The automatic frame rate: 60 while the console keeps up. A scene that takes
// 20 to 30 ms a frame is shown for one or two of the screen's 16.7 ms in turn,
// which looks worse than an even 30, so such a scene gets 30; and 60 again once
// the game's thread would be done in time for it. Coming back too early costs a
// second of stutter, so each time that happens the next try waits twice as long.
class AutoRate {
public:
    static constexpr float kSlowMs = 19.0f;   // a frame at 60, on average: under 53 fps
    static constexpr float kEasyMs = 12.5f;   // the thread's own work a frame, for 60 to hold
    static constexpr float kHitchMs = 120.0f; // loading, not the scene
    static constexpr int kFirstWait = 3, kLongestWait = 48;

    int rate() const { return rate_; }

    // Once a frame: how long since the last, and how long the game's thread
    // worked in it (0: not known, then 30 stays until something resets this).
    int frame(float ms, float workMs) {
        if (ms <= 0.0f || ms > kHitchMs) return rate_;
        ++frames_;
        total_ += ms;
        work_ += workMs;
        if (total_ < 1000.0f) return rate_;
        const float each = total_ / static_cast<float>(frames_), work = work_ / static_cast<float>(frames_);
        frames_ = 0;
        total_ = work_ = 0.0f;
        ++seconds_;  // (at this rate)
        if (rate_ == 60) {
            run_ = each > kSlowMs ? run_ + 1 : 0;
            if (seconds_ == 30) wait_ = kFirstWait;  // (it held)
            if (run_ == 2) {
                if (tried_ && seconds_ < 15) wait_ = wait_ * 2 > kLongestWait ? kLongestWait : wait_ * 2;
                turn(30);
            }
        } else {
            run_ = work > 0.0f && work < kEasyMs ? run_ + 1 : 0;
            if (run_ >= wait_) {
                tried_ = true;
                turn(60);
            }
        }
        return rate_;
    }
    void reset() { *this = AutoRate(); }

private:
    void turn(int rate) {
        rate_ = rate;
        run_ = seconds_ = 0;
    }
    int rate_ = 60, frames_ = 0, run_ = 0, seconds_ = 0, wait_ = kFirstWait;
    float total_ = 0.0f, work_ = 0.0f;
    bool tried_ = false;
};

enum Item { Fps, FpsLock, Dynamic, Handheld, Docked, Rumble, Strength, Close, kItems };

struct Turn {
    int change = 0;       // the item under the cursor, one place back (-1) or on (1)
    bool closed = false;  // the menu went away just now
};

class Menu {
public:
    bool open() const { return open_; }
    int row() const { return row_; }

    // once a pad read; `allowed`: it may come up now
    Turn input(uint64_t held, bool allowed) {
        const uint64_t down = held & ~before_;
        before_ = held;
        Turn turn;
        const bool pair = (held & kBoth) == kBoth && (down & kBoth) != 0;
        if (!open_) {
            if (letGo_ && (held & ~kSticks) == 0) {
                letGo_ = false;
            }
            if (pair && allowed) {
                open_ = true;
                row_ = 0;
            }
            return turn;
        }
        if (down & kUp) {
            row_ = (row_ + kItems - 1) % kItems;
        } else if (down & kDown) {
            row_ = (row_ + 1) % kItems;
        } else if (row_ != Close && (down & (kLeft | kRight | kA))) {
            turn.change = down & kLeft ? -1 : 1;
        }
        if (pair || (down & kB) || (row_ == Close && (down & kA))) {
            open_ = false;
            letGo_ = true;
            turn.closed = true;
        }
        return turn;
    }

    // The game sees no buttons: the menu is up, or what closed it is still held.
    bool holdsPads() const { return open_ || letGo_; }

private:
    bool open_ = false, letGo_ = false;
    int row_ = 0;
    uint64_t before_ = 0;
};

}  // namespace b3quick
