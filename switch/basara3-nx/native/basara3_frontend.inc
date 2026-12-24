// What the port's own screens share: the player's settings, and the updater.
#pragma once

#include <atomic>
#include <cstdint>
#include <string>

namespace b3 {

// sdmc:/switch/basara3-nx/settings.ini, written by the Settings screen and by the
// menu over the running game (+ and - together) - there on the game's thread, read
// on the render thread.
// "Normal" cameras are what the player asked for after run 12 (the game's own
// right stick, turned round on both axes).
struct Settings {
    std::atomic<bool> fpsCounter{true};
    std::atomic<bool> dynamicResolution{true};  // a step down when the GPU is the limit
    std::atomic<int> handheldLines{720}, dockedLines{1080};  // the resolution it starts from (basara3_quick.inc)
    bool cameraXNormal = true;
    bool cameraYNormal = true;
    bool music = true;  // the start menu's
};
extern Settings g_settings;

enum class UpdatePhase { Idle, Checking, UpToDate, Available, Downloading, Installed, Failed };

struct UpdateStatus {
    UpdatePhase phase = UpdatePhase::Idle;
    std::string message;
    int permille = -1;
};

void UpdateCheck(const char* currentVersion);  // returns at once; ask UpdateGet
void UpdateInstall();                          // after Available
void UpdateCancel();                           // ask the worker to stop; returns at once
void UpdateFinish();                           // and wait a moment for it, leaving the menu
UpdateStatus UpdateGet();
bool UpdateRelaunch();  // after Installed: the new NRO next; false if the loader cannot

}  // namespace b3
