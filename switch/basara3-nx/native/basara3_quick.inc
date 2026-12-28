// The settings, in tabs, the same in the start menu and in the menu over the
// running game (+ and - together): what they hold and how the buttons move them. Nothing of the console here, so it is tested on a PC too
// (tools/tests/frontend/). Buttons are libnx's HidNpadButton bits.
#pragma once

#include <cstdint>

#include "basara3_text.inc"

namespace b3quick {

constexpr uint64_t kA = 1u << 0, kB = 1u << 1, kPlus = 1u << 10, kMinus = 1u << 11;
constexpr uint64_t kLeft = 1u << 12 | 1u << 16, kUp = 1u << 13 | 1u << 17, kRight = 1u << 14 | 1u << 18,
                   kDown = 1u << 15 | 1u << 19;  // (the cross and the left stick)
constexpr uint64_t kTabLeft = 1u << 6 | 1u << 8, kTabRight = 1u << 7 | 1u << 9;  // L or ZL, R or ZR
constexpr uint64_t kSticks = 0xFFull << 16;      // both sticks' directions
constexpr uint64_t kBoth = kPlus | kMinus;

// The heights to choose from, in lines: never under the Wii's own 480.
constexpr int kHandheld[] = {720, 630, 540, 480};
constexpr int kDocked[] = {1080, 900, 720, 540};
constexpr int kRumble[] = {100, 75, 50, 25};  // strength, percent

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

enum Item {
    Fps, Music,
    Dynamic, Handheld, Docked,
    Rumble, Strength, CameraX, CameraY,
    Health, Basara, Drive, OneHit, Money,
    Language0, Language1, Language2, Language3,  // (as b3text::kNames)
    Close,  // the last row of every tab
};

struct Tab {
    b3text::Id name;
    int count;
    Item items[6];
};
constexpr Tab kTabs[] = {
    {b3text::Id::TabGame, 3, {Fps, Music, Close}},
    {b3text::Id::TabGraphics, 4, {Dynamic, Handheld, Docked, Close}},
    {b3text::Id::TabControllers, 5, {Rumble, Strength, CameraX, CameraY, Close}},
    {b3text::Id::TabCheats, 6, {Health, Basara, Drive, OneHit, Money, Close}},
    {b3text::Id::TabLanguage, 5, {Language0, Language1, Language2, Language3, Close}},
};
constexpr int kTabCount = sizeof(kTabs) / sizeof(kTabs[0]);

// where the player is in them
struct Place {
    int tab = 0, row = 0;

    Item item() const { return kTabs[tab].items[row]; }

    // buttons just pressed; the answer: the item changes, back (-1) or on (1)
    int move(uint64_t down) {
        const int rows = kTabs[tab].count;
        if (down & (kTabLeft | kTabRight)) {
            tab = (tab + (down & kTabLeft ? kTabCount - 1 : 1)) % kTabCount;
            row = 0;
        } else if (down & kUp) {
            row = (row + rows - 1) % rows;
        } else if (down & kDown) {
            row = (row + 1) % rows;
        } else if (item() != Close && (down & (kLeft | kRight | kA))) {
            return down & kLeft ? -1 : 1;
        }
        return 0;
    }
};

struct Turn {
    int change = 0;       // the item under the cursor, one place back (-1) or on (1)
    bool closed = false;  // the menu went away just now
};

class Menu {
public:
    bool open() const { return open_; }
    const Place& place() const { return place_; }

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
                place_.row = 0;  // (the tab stays the one of last time)
            }
            return turn;
        }
        turn.change = place_.move(down);
        if (pair || (down & kB) || (place_.item() == Close && (down & kA))) {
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
    Place place_;
    uint64_t before_ = 0;
};

}  // namespace b3quick
