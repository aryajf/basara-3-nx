// The port's own front: the start menu (Start game, Settings, Update game,
// Exit) with its music, and the splash with a loading bar that stays up from
// the boot until the game's opening movie, over the toolkit's text and the
// Wii's first screens. Pictures and music: tools/make-assets.py.
//
// The toolkit asks through weak hooks (WiinxBootMenu, WiinxBootSplash and the
// port-menu ones). How far the boot is comes from the files the game opens:
// fsFsOpenFile is wrapped at link time (link_libraries.txt).
#if defined(__SWITCH__)

#include <switch.h>

#include <mpg123.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <thread>

#include "basara3_frontend.inc"
#include "basara3_quick.inc"
#include "basara3_release.inc"
#include "basara3_ui.inc"
#include "switch_layout.h"

void SwitchBootLogExternal(const char* text) noexcept;  // (app/main.cpp) boot.log

#define B3_ASSET(name)                        \
    extern "C" const unsigned char name[];    \
    extern "C" const unsigned char name##_end[]
B3_ASSET(b3_menu0);
B3_ASSET(b3_menu1);
B3_ASSET(b3_menu2);
B3_ASSET(b3_menu3);
B3_ASSET(b3_splash0);  // a picture for each language: the tip is in it
B3_ASSET(b3_splash1);
B3_ASSET(b3_splash2);
B3_ASSET(b3_splash3);
B3_ASSET(b3_splashfill);
B3_ASSET(b3_font_splash);
B3_ASSET(b3_seed);
B3_ASSET(b3_music);
B3_ASSET(b3_font_small);
B3_ASSET(b3_font_big);
extern "C" const char b3_version[];
#define B3_SIZE(name) static_cast<size_t>(name##_end - name)

namespace b3 {
Settings g_settings;
}

namespace {

using b3::g_settings;
using b3::Say;
using T = b3text::Id;
using b3ui::Canvas;
using b3ui::Font;

uint64_t NowMs() { return armTicksToNs(armGetSystemTick()) / 1000000u; }

constexpr int kFirstShown = 20;  // permille, on the splash before the boot moves

// The menu's framebuffer stays up, with the splash in it, until the boot splash
// (WiinxBootSplash) is ready to take the window: closed any earlier, the screen
// was black for a moment between the two - a blink.
Framebuffer g_menuFrame{};
bool g_menuFrameUp = false;

void CloseMenuFrame() {
    if (g_menuFrameUp) {
        framebufferClose(&g_menuFrame);
        g_menuFrameUp = false;
    }
}

bool LoadSplash(Canvas& into) {
    switch (g_settings.language) {
    case 1: return b3ui::LoadJpeg(into, b3_splash1, B3_SIZE(b3_splash1));
    case 2: return b3ui::LoadJpeg(into, b3_splash2, B3_SIZE(b3_splash2));
    case 3: return b3ui::LoadJpeg(into, b3_splash3, B3_SIZE(b3_splash3));
    default: return b3ui::LoadJpeg(into, b3_splash0, B3_SIZE(b3_splash0));
    }
}

// the splash with its bar at `permille`, whole, into `into`; false without the pictures
bool DrawSplash(b3ui::Canvas& into, int permille) {
    b3ui::Canvas full, strip;
    b3ui::Font font;
    if (!LoadSplash(into) ||
        !b3ui::LoadJpeg(full, b3_splashfill, B3_SIZE(b3_splashfill)) ||
        !font.load(b3_font_splash, B3_SIZE(b3_font_splash)) ||
        !b3ui::LoadStrip(strip, into, full, font, permille)) {
        return false;
    }
    b3ui::Paste(into, strip, b3ui::kLoadX, b3ui::kLoadY);
    return true;
}

// ---------- settings on the card

void LoadSettings() {
    std::string text;
    if (FILE* f = std::fopen(WIINX_GAME_PATH("settings.ini"), "rb")) {
        char buffer[1024];
        const size_t n = std::fread(buffer, 1, sizeof(buffer), f);
        std::fclose(f);
        text.assign(buffer, n);
    }
    const auto read = [&](const char* name, auto& into) {
        const std::string value = b3release::Setting(text, name);
        if (!value.empty()) {
            into = value == "1";
        }
    };
    read("fps_counter", g_settings.fpsCounter);
    if (b3release::Setting(text, "full_resolution") == "1") {  // (as build 20 and older wrote it)
        g_settings.dynamicResolution = false;
    }
    read("dynamic_resolution", g_settings.dynamicResolution);
    g_settings.handheldLines =
        b3quick::Known(b3quick::kHandheld, std::atoi(b3release::Setting(text, "resolution_handheld").c_str()));
    g_settings.dockedLines =
        b3quick::Known(b3quick::kDocked, std::atoi(b3release::Setting(text, "resolution_docked").c_str()));
    g_settings.language = b3text::Language(b3release::Setting(text, "language"));
    read("rumble", g_settings.rumble);
    const int strength = std::atoi(b3release::Setting(text, "rumble_strength").c_str());
    if (strength != 0) {  // (none written yet: the default stays)
        g_settings.rumblePercent = b3quick::Known(b3quick::kRumble, strength);
    }
    read("camera_x_normal", g_settings.cameraXNormal);
    read("camera_y_normal", g_settings.cameraYNormal);
    read("menu_music", g_settings.music);
    read("cheat_health", g_settings.cheatHealth);
    read("cheat_basara", g_settings.cheatBasara);
    read("cheat_drive", g_settings.cheatDrive);
    read("cheat_one_hit", g_settings.cheatOneHit);
    read("cheat_money", g_settings.cheatMoney);
}

void SaveSettings() {
    if (FILE* f = std::fopen(WIINX_GAME_PATH("settings.ini"), "wb")) {
        std::fprintf(f,
                     "fps_counter=%d\ndynamic_resolution=%d\nresolution_handheld=%d\nresolution_docked=%d\n"
                     "camera_x_normal=%d\ncamera_y_normal=%d\nmenu_music=%d\nrumble=%d\nrumble_strength=%d\n"
                     "cheat_health=%d\ncheat_basara=%d\ncheat_drive=%d\ncheat_one_hit=%d\ncheat_money=%d\n"
                     "language=%s\n",
                     g_settings.fpsCounter.load(), g_settings.dynamicResolution.load(), g_settings.handheldLines.load(),
                     g_settings.dockedLines.load(), g_settings.cameraXNormal.load(), g_settings.cameraYNormal.load(),
                     g_settings.music.load(), g_settings.rumble.load(), g_settings.rumblePercent.load(),
                     g_settings.cheatHealth.load(), g_settings.cheatBasara.load(), g_settings.cheatDrive.load(),
                     g_settings.cheatOneHit.load(), g_settings.cheatMoney.load(), b3text::kCodes[g_settings.language]);
        std::fclose(f);
        fsdevCommitDevice("sdmc");
    }
}

// ---------- the choices that the start menu and the menu over the game share

std::vector<std::string> TabNames() {
    std::vector<std::string> names;
    for (const b3quick::Tab& tab : b3quick::kTabs) {
        names.push_back(Say(tab.name));
    }
    return names;
}

b3ui::Row RowFor(b3quick::Item item, T close) {
    const auto onOff = [](bool v) { return std::string(Say(v ? T::On : T::Off)); };
    const auto camera = [](bool v) { return std::string(Say(v ? T::Normal : T::Inverted)); };
    switch (item) {
    case b3quick::Fps: return {Say(T::Fps), onOff(g_settings.fpsCounter)};
    case b3quick::Music: return {Say(T::Music), onOff(g_settings.music)};
    case b3quick::Dynamic: return {Say(T::Dynamic), onOff(g_settings.dynamicResolution)};
    case b3quick::Handheld: return {Say(T::Handheld), std::to_string(g_settings.handheldLines) + "p"};
    case b3quick::Docked: return {Say(T::Docked), std::to_string(g_settings.dockedLines) + "p"};
    case b3quick::Rumble: return {Say(T::Rumble), onOff(g_settings.rumble)};
    case b3quick::Strength: return {Say(T::Strength), std::to_string(g_settings.rumblePercent) + "%"};
    case b3quick::CameraX: return {Say(T::CameraX), camera(g_settings.cameraXNormal)};
    case b3quick::CameraY: return {Say(T::CameraY), camera(g_settings.cameraYNormal)};
    case b3quick::Health: return {Say(T::Health), onOff(g_settings.cheatHealth)};
    case b3quick::Basara: return {Say(T::Basara), onOff(g_settings.cheatBasara)};
    case b3quick::Drive: return {Say(T::Drive), onOff(g_settings.cheatDrive)};
    case b3quick::OneHit: return {Say(T::OneHit), onOff(g_settings.cheatOneHit)};
    case b3quick::Money: return {Say(T::Money), onOff(g_settings.cheatMoney)};
    case b3quick::Language0:
    case b3quick::Language1:
    case b3quick::Language2:
    case b3quick::Language3: {
        const int which = item - b3quick::Language0;
        return {b3text::kNames[which], which == g_settings.language ? Say(T::Selected) : ""};
    }
    case b3quick::Close: break;
    }
    return {Say(close), ""};
}

std::vector<b3ui::Row> RowsOf(int tab, T close) {
    std::vector<b3ui::Row> rows;
    for (int i = 0; i < b3quick::kTabs[tab].count; ++i) {
        rows.push_back(RowFor(b3quick::kTabs[tab].items[i], close));
    }
    return rows;
}

void Change(b3quick::Item item, int by) {
    const auto turn = [](std::atomic<bool>& value) { value = !value; };
    switch (item) {
    case b3quick::Fps: turn(g_settings.fpsCounter); break;
    case b3quick::Music: turn(g_settings.music); break;
    case b3quick::Dynamic: turn(g_settings.dynamicResolution); break;
    // (from the highest down: right goes to the higher one)
    case b3quick::Handheld:
        g_settings.handheldLines = b3quick::Step(b3quick::kHandheld, g_settings.handheldLines, -by);
        break;
    case b3quick::Docked: g_settings.dockedLines = b3quick::Step(b3quick::kDocked, g_settings.dockedLines, -by); break;
    case b3quick::Rumble:
        turn(g_settings.rumble);
        b3::RumbleRefresh();
        break;
    case b3quick::Strength:  // (from the strongest down, as the heights)
        g_settings.rumblePercent = b3quick::Step(b3quick::kRumble, g_settings.rumblePercent, -by);
        b3::RumbleRefresh();
        break;
    case b3quick::CameraX: turn(g_settings.cameraXNormal); break;
    case b3quick::CameraY: turn(g_settings.cameraYNormal); break;
    case b3quick::Health: turn(g_settings.cheatHealth); break;
    case b3quick::Basara: turn(g_settings.cheatBasara); break;
    case b3quick::Drive: turn(g_settings.cheatDrive); break;
    case b3quick::OneHit: turn(g_settings.cheatOneHit); break;
    case b3quick::Money: turn(g_settings.cheatMoney); break;
    case b3quick::Language0:
    case b3quick::Language1:
    case b3quick::Language2:
    case b3quick::Language3: g_settings.language = item - b3quick::Language0; break;
    case b3quick::Close: break;
    }
}

const char* NoteFor(b3quick::Item item, T otherwise) {
    switch (item) {
    case b3quick::Music: return Say(T::NoteMusic);
    case b3quick::Dynamic: return Say(T::NoteDynamic);
    case b3quick::Handheld: return Say(T::NoteHandheld);
    case b3quick::Docked: return Say(T::NoteDocked);
    case b3quick::Health: return Say(T::NoteHealth);
    case b3quick::Basara:
    case b3quick::Drive: return Say(T::NoteGauge);
    case b3quick::OneHit: return Say(T::NoteOneHit);
    case b3quick::Money: return Say(T::NoteMoney);
    case b3quick::Language0:
    case b3quick::Language1:
    case b3quick::Language2:
    case b3quick::Language3: return Say(T::NoteLanguage);
    default: return Say(otherwise);
    }
}

// ---------- the menu's music (the game has its own audio later: all given back)

class Music {
public:
    void start() {
        if (B3_SIZE(b3_music) == 0 || thread_.joinable()) {
            return;
        }
        stop_.store(false);
        thread_ = std::thread([this] { play(); });
    }
    void stop() {  // fades out over a quarter of a second
        stop_.store(true);
        if (thread_.joinable()) {
            thread_.join();
        }
    }

private:
    static constexpr size_t kBytes = 0x2000;  // 2048 stereo samples, 43 ms
    std::thread thread_;
    std::atomic<bool> stop_{false};

    // one buffer of the song, over again from the start at its end
    bool fill(mpg123_handle* mp3, unsigned char* into) {
        size_t have = 0;
        for (int turns = 0; have < kBytes && turns < 64; ++turns) {
            size_t done = 0;
            const int result = mpg123_read(mp3, into + have, kBytes - have, &done);
            have += done;
            if (result == MPG123_NEED_MORE || result == MPG123_DONE) {
                if (!open(mp3)) {
                    return false;
                }
            } else if (result != MPG123_OK && result != MPG123_NEW_FORMAT) {
                return false;
            }
        }
        std::memset(into + have, 0, kBytes - have);
        return true;
    }
    bool open(mpg123_handle* mp3) {
        mpg123_close(mp3);
        return mpg123_open_feed(mp3) == MPG123_OK && mpg123_feed(mp3, b3_music, B3_SIZE(b3_music)) == MPG123_OK;
    }
    void play() {
        if (R_FAILED(audoutInitialize())) {
            return;
        }
        mpg123_init();
        mpg123_handle* mp3 = mpg123_new(nullptr, nullptr);
        unsigned char* memory = static_cast<unsigned char*>(std::aligned_alloc(0x1000, 3 * kBytes));
        AudioOutBuffer buffers[3]{};
        if (mp3 != nullptr && memory != nullptr) {
            mpg123_param(mp3, MPG123_ADD_FLAGS, MPG123_QUIET, 0);
            mpg123_param(mp3, MPG123_FORCE_RATE, 48000, 0);
            mpg123_format_none(mp3);
            mpg123_format(mp3, 48000, MPG123_STEREO, MPG123_ENC_SIGNED_16);
            if (open(mp3) && R_SUCCEEDED(audoutStartAudioOut())) {
                for (int i = 0; i < 3; ++i) {
                    buffers[i].buffer = memory + i * kBytes;
                    buffers[i].buffer_size = kBytes;
                    buffers[i].data_size = kBytes;
                    fill(mp3, memory + i * kBytes);
                    audoutAppendAudioOutBuffer(&buffers[i]);
                }
                int gain = 256, idle = 0;
                while (gain > 0 && idle < 20) {
                    AudioOutBuffer* released = nullptr;
                    u32 count = 0;
                    if (R_FAILED(audoutWaitPlayFinish(&released, &count, 100'000'000ull)) || released == nullptr) {
                        ++idle;
                        gain = stop_.load() ? 0 : gain;
                        continue;
                    }
                    idle = 0;
                    if (!fill(mp3, static_cast<unsigned char*>(released->buffer))) {
                        break;
                    }
                    if (stop_.load()) {
                        gain -= 42;
                    }
                    if (gain < 256) {
                        auto* samples = static_cast<int16_t*>(released->buffer);
                        for (size_t i = 0; i < kBytes / 2; ++i) {
                            samples[i] = static_cast<int16_t>(samples[i] * std::max(gain, 0) / 256);
                        }
                    }
                    audoutAppendAudioOutBuffer(released);
                }
                audoutStopAudioOut();
            }
        }
        if (mp3 != nullptr) {
            mpg123_delete(mp3);
        }
        mpg123_exit();
        audoutExit();
        std::free(memory);
    }
};

// ---------- the start menu

enum class Screen { Menu, Settings, Update };

class Menu {
public:
    // false: no screen to draw on (the game starts as if there were no menu)
    bool open() {
        if (!small_.load(b3_font_small, B3_SIZE(b3_font_small)) || !big_.load(b3_font_big, B3_SIZE(b3_font_big))) {
            return false;
        }
        const unsigned char* data[4] = {b3_menu0, b3_menu1, b3_menu2, b3_menu3};
        const size_t size[4] = {B3_SIZE(b3_menu0), B3_SIZE(b3_menu1), B3_SIZE(b3_menu2), B3_SIZE(b3_menu3)};
        for (int i = 0; i < 4; ++i) {
            if (!b3ui::LoadJpeg(art_[i], data[i], size[i]) || art_[i].width != b3ui::kWidth ||
                art_[i].height != b3ui::kHeight) {
                return false;
            }
        }
        if (R_FAILED(framebufferCreate(&g_menuFrame, nwindowGetDefault(), b3ui::kWidth, b3ui::kHeight,
                                       PIXEL_FORMAT_RGBA_8888, 2))) {
            return false;
        }
        g_menuFrameUp = true;
        if (R_FAILED(framebufferMakeLinear(&g_menuFrame))) {
            CloseMenuFrame();
            return false;
        }
        return true;
    }

    // true: the player chose to leave the program
    bool run() {
        padConfigureInput(1, HidNpadStyleSet_NpadStandard);
        padInitializeDefault(&pad_);
        hidInitializeTouchScreen();
        if (g_settings.music) {
            music_.start();
        }
        int leave = -1;  // 0 the game, 1 out
        std::string drawn;
        while (leave < 0 && appletMainLoop()) {
            padUpdate(&pad_);
            const u64 down = padGetButtonsDown(&pad_);
            const int tapped = tap();
            switch (screen_) {
            case Screen::Menu: leave = onMenu(down, tapped); break;
            case Screen::Settings: onSettings(down); break;
            case Screen::Update: leave = onUpdate(down); break;
            }
            // (two buffers: draw only what changed)
            const std::string now = state();
            if (leave < 0 && now != drawn) {
                draw();
                drawn = now;
            } else {
                svcSleepThread(16'000'000);
            }
        }
        b3::UpdateFinish();
        if (leave == 0) {
            drawSplash();
        }
        music_.stop();
        if (leave != 0) {
            CloseMenuFrame();  // (else: by the boot splash, when it takes over)
        }
        return leave != 0;
    }

private:
    PadState pad_{};
    Canvas art_[4], canvas_;
    Font small_, big_;
    Music music_;
    Screen screen_ = Screen::Menu;
    int item_ = 0;
    b3quick::Place place_;
    bool touching_ = false;

    void show(const Canvas& picture) {
        u32 stride = 0;
        auto* out = static_cast<unsigned char*>(framebufferBegin(&g_menuFrame, &stride));
        if (out != nullptr) {
            for (int y = 0; y < b3ui::kHeight; ++y) {
                std::memcpy(out + static_cast<size_t>(y) * stride,
                            picture.pixels.data() + static_cast<size_t>(y) * b3ui::kWidth, b3ui::kWidth * 4);
            }
            framebufferEnd(&g_menuFrame);
        }
    }

    // while the game's own start takes over
    void drawSplash() {
        if (DrawSplash(canvas_, kFirstShown)) {
            show(canvas_);
            show(canvas_);
        }
    }

    int tap() {  // the menu item touched just now, or -1
        HidTouchScreenState state{};
        const bool now = hidGetTouchScreenStates(&state, 1) != 0 && state.count > 0;
        const bool fresh = now && !touching_;
        touching_ = now;
        if (!fresh) {
            return -1;
        }
        static constexpr int kBoxes[4][4] = {{67, 137, 553, 229}, {86, 233, 473, 303}, {64, 309, 511, 384}, {80, 386, 440, 465}};
        const int x = state.touches[0].x, y = state.touches[0].y;
        for (int i = 0; i < 4; ++i) {
            if (x >= kBoxes[i][0] && x < kBoxes[i][2] && y >= kBoxes[i][1] && y < kBoxes[i][3]) {
                return i;
            }
        }
        return -1;
    }

    int onMenu(u64 down, int tapped) {
        if (down & HidNpadButton_AnyUp) {
            item_ = (item_ + 3) % 4;
        }
        if (down & HidNpadButton_AnyDown) {
            item_ = (item_ + 1) % 4;
        }
        if (tapped >= 0) {
            item_ = tapped;
        }
        if (!(down & HidNpadButton_A) && tapped < 0) {
            return -1;
        }
        switch (item_) {
        case 0: return 0;
        case 1: screen_ = Screen::Settings; place_ = {}; break;
        case 2: screen_ = Screen::Update; b3::UpdateCheck(b3_version); break;
        default: return 1;
        }
        return -1;
    }

    std::vector<b3ui::Row> rows() const { return RowsOf(place_.tab, T::Back); }

    void onSettings(u64 down) {
        if (const int by = place_.move(down); by != 0) {
            Change(place_.item(), by);
            if (place_.item() == b3quick::Music) {
                g_settings.music ? music_.start() : music_.stop();
            }
        }
        if ((down & HidNpadButton_B) || ((down & HidNpadButton_A) && place_.item() == b3quick::Close)) {
            SaveSettings();
            screen_ = Screen::Menu;
        }
    }

    int onUpdate(u64 down) {
        const b3::UpdateStatus status = b3::UpdateGet();
        if (status.phase == b3::UpdatePhase::Installed) {
            if (down & HidNpadButton_A) {
                b3::UpdateRelaunch();  // (without it: back to the homebrew menu)
                return 1;
            }
            return -1;
        }
        if (status.phase == b3::UpdatePhase::Available && (down & HidNpadButton_A)) {
            b3::UpdateInstall();
        } else if (down & HidNpadButton_B) {
            b3::UpdateCancel();
            screen_ = Screen::Menu;
        }
        return -1;
    }

    std::string state() {
        std::string s = std::to_string(static_cast<int>(screen_)) + ":" + std::to_string(item_) + ":" +
                        std::to_string(place_.tab) + ":" + std::to_string(place_.row);
        s += ":" + std::to_string(g_settings.language);
        if (screen_ == Screen::Settings) {
            for (const b3ui::Row& row : rows()) {
                s += row.value;
            }
        } else if (screen_ == Screen::Update) {
            const b3::UpdateStatus status = b3::UpdateGet();
            s += std::to_string(static_cast<int>(status.phase)) + ":" + std::to_string(status.permille / 5) + status.message;
        }
        return s;
    }

    void draw() {
        canvas_ = art_[item_];
        if (screen_ == Screen::Settings) {
            b3ui::SettingsScreen(canvas_, small_, big_, Say(T::Settings), Say(T::Keys), TabNames(), place_.tab, rows(),
                                 place_.row, NoteFor(place_.item(), T::NoteStart));
        } else if (screen_ == Screen::Update) {
            const b3::UpdateStatus status = b3::UpdateGet();
            const char* hint = status.phase == b3::UpdatePhase::Available   ? Say(T::KeysAvailable)
                               : status.phase == b3::UpdatePhase::Installed ? Say(T::KeysInstalled)
                                                                            : Say(T::KeysBack);
            b3ui::UpdateScreen(canvas_, small_, big_, Say(T::Update), status.message, status.permille, hint);
        }
        show(canvas_);
    }
};

// ---------- the splash and its loading bar

struct Splash {
    std::atomic<bool> active{false};
    std::atomic<uint64_t> started{0}, strap{0}, done{0};
    std::atomic<int> target{30};  // permille
    int shown = kFirstShown;
    uint64_t last = 0;
    Canvas picture, full, strip, boot;
    Font font;
    uint32_t stripVersion = 0;
    int stripShows = -1;
} g_splash;

// ---------- the menu over the running game, + and - together
//
// The buttons move it on the game's thread; its picture is drawn on the render
// thread, again only when something in it changed.
struct Quick {
    b3quick::Menu menu;                  // (game thread)
    b3quick::PairFilter pair[8];         // (game thread) a controller each
    std::atomic<int> shown{-1};          // tab * 16 + row; -1: not on the screen
    Canvas canvas;                       // (render thread, as all below)
    Font small, big;
    bool fonts = false;
    std::string drawn;
    uint32_t version = 0;
} g_quick;

constexpr uint64_t kFadeHoldMs = 250, kFadeMs = 600;
// The wrist strap screen, from the opening of its file: A is pressed for the
// player between the first two, and the splash gives way at the third - before
// the save messages, which are the player's to see and to answer. (On the PC the
// save is first read 3.7 s after that file, with a save or without.)
constexpr uint64_t kStrapPressFromMs = 1500, kStrapPressUntilMs = 2900, kStrapDoneMs = 3200;

void SplashDone(const char* why) {
    uint64_t expected = 0;
    if (g_splash.done.compare_exchange_strong(expected, NowMs())) {
        g_splash.target.store(1000);
        char line[120];
        std::snprintf(line, sizeof(line), "[splash] done after %llu ms: %s",
                      static_cast<unsigned long long>(NowMs() - g_splash.started.load()), why);
        SwitchBootLogExternal(line);
    }
}

void Reached(int permille) {
    int before = g_splash.target.load();
    while (before < permille && !g_splash.target.compare_exchange_weak(before, permille)) {
    }
}

void FileOpened(const char* path) {
    if (!g_splash.active.load(std::memory_order_relaxed) || g_splash.done.load() != 0 || path == nullptr) {
        return;
    }
    const auto has = [path](const char* part) { return std::strstr(path, part) != nullptr; };
    if (has("shaderWii.arc")) {
        Reached(250);
    } else if (has("basara.arc")) {
        Reached(400);
    } else if (has("init_wii.arc")) {
        Reached(550);
    } else if (has("jpn/save.arc")) {
        Reached(680);
    } else if (has("strap_world.arc")) {
        uint64_t none = 0;
        g_splash.strap.compare_exchange_strong(none, NowMs());
        Reached(900);
    } else if (has("/movie/") || has("jpn/title.arc")) {
        SplashDone(path);
    }
}

}  // namespace

extern "C" Result __real_fsFsOpenFile(FsFileSystem* fs, const char* path, u32 mode, FsFile* out);
extern "C" Result __wrap_fsFsOpenFile(FsFileSystem* fs, const char* path, u32 mode, FsFile* out) {
    FileOpened(path);
    return __real_fsFsOpenFile(fs, path, mode, out);
}

// ---------- the toolkit's hooks

// shaders compiled before this build was made (the toolkit reads them for what
// the console's own cache does not have): fewer first-time stalls
extern "C" const unsigned char* WiinxSeedShaderPack(size_t* size) {
    *size = B3_SIZE(b3_seed);
    return b3_seed;
}

extern "C" int WiinxBootMenu() {
    LoadSettings();
    auto menu = std::make_unique<Menu>();  // (its pictures go back to the game after)
    if (!menu->open()) {
        SwitchBootLogExternal("[menu] no start menu (no pictures, or no framebuffer)");
        return 0;
    }
    SwitchBootLogExternal("[menu] start menu");
    const bool leave = menu->run();
    return leave ? 1 : 0;
}

extern "C" const uint32_t* WiinxBootSplash(uint32_t* width, uint32_t* height) {
    const bool drawn =
        LoadSplash(g_splash.picture) &&
        b3ui::LoadJpeg(g_splash.full, b3_splashfill, B3_SIZE(b3_splashfill)) &&
        g_splash.font.load(b3_font_splash, B3_SIZE(b3_font_splash)) &&
        b3ui::LoadStrip(g_splash.strip, g_splash.picture, g_splash.full, g_splash.font, kFirstShown);
    if (drawn) {
        g_splash.boot = g_splash.picture;
        b3ui::Paste(g_splash.boot, g_splash.strip, b3ui::kLoadX, b3ui::kLoadY);
    }
    CloseMenuFrame();  // (only now: the toolkit draws this picture straight after)
    if (!drawn) {
        return nullptr;
    }
    g_splash.started.store(NowMs());
    g_splash.active.store(true);
    *width = static_cast<uint32_t>(g_splash.boot.width);
    *height = static_cast<uint32_t>(g_splash.boot.height);
    return g_splash.boot.pixels.data();
}

extern "C" bool WiinxPortMenuIdlePresent() { return g_splash.active.load(); }

// (gx_native_switch.cpp: the same fields in the same order)
struct WiinxOverlayImage {
    const uint32_t* pixels;
    uint32_t width, height;
    uint32_t version;
    uint32_t scale;
    int32_t x, y;
    uint32_t alpha;
};

static uint32_t QuickOverlay(WiinxOverlayImage* images, uint32_t max, uint32_t screenWidth, uint32_t screenHeight) {
    constexpr uint32_t kSlot = 2;  // (0 and 1 are the splash's: the toolkit keeps a texture for each)
    const int shown = g_quick.shown.load(std::memory_order_relaxed);
    if (shown < 0 || max <= kSlot) {
        return 0;
    }
    const b3quick::Place place{shown / 16, shown % 16};
    if (!g_quick.fonts) {
        g_quick.fonts = g_quick.small.load(b3_font_small, B3_SIZE(b3_font_small)) &&
                        g_quick.big.load(b3_font_big, B3_SIZE(b3_font_big));
    }
    const std::vector<b3ui::Row> rows = RowsOf(place.tab, T::Close);
    std::string state = std::to_string(shown) + ":" + std::to_string(g_settings.language);
    for (const b3ui::Row& each : rows) {
        state += ":" + each.value;
    }
    if (state != g_quick.drawn) {
        b3ui::QuickScreen(g_quick.canvas, g_quick.small, g_quick.big, Say(T::PortMenu), TabNames(), place.tab, rows,
                          place.row, NoteFor(place.item(), T::NoteRunning));
        g_quick.drawn = state;
        ++g_quick.version;
    }
    const uint32_t scale = std::max<uint32_t>(100, screenWidth * 100 / b3ui::kWidth);
    const int32_t width = b3ui::kQuickWidth * scale / 100, height = b3ui::kQuickHeight * scale / 100;
    images[0] = images[1] = WiinxOverlayImage{};
    images[kSlot] = {g_quick.canvas.pixels.data(),
                     b3ui::kQuickWidth,
                     b3ui::kQuickHeight,
                     g_quick.version,
                     scale,
                     (static_cast<int32_t>(screenWidth) - width) / 2,
                     (static_cast<int32_t>(screenHeight) - height) / 2,
                     235};
    return kSlot + 1;
}

extern "C" uint32_t WiinxPortMenuOverlays(WiinxOverlayImage* images, uint32_t max, uint32_t screenWidth,
                                          uint32_t screenHeight) {
    if (!g_splash.active.load()) {
        return QuickOverlay(images, max, screenWidth, screenHeight);
    }
    if (max < 2) {
        return 0;
    }
    const uint64_t now = NowMs(), started = g_splash.started.load(), done = g_splash.done.load();
    uint32_t alpha = 0;  // opaque
    if (done != 0 && now > done + kFadeHoldMs) {
        const uint64_t into = now - done - kFadeHoldMs;
        if (into >= kFadeMs) {
            g_splash.active.store(false);
            return 0;
        }
        alpha = static_cast<uint32_t>(1 + 253 * (kFadeMs - into) / kFadeMs);
    }
    const uint64_t strap = g_splash.strap.load();
    if (done == 0 && strap != 0 && now > strap + kStrapDoneMs) {
        SplashDone("past the strap screen");
    }
    if (done == 0 && now - started > 180000) {
        SplashDone("three minutes");
    }
    // toward the last milestone reached, and slowly on while nothing happens
    const uint64_t passed = g_splash.last != 0 ? now - g_splash.last : 0;
    if (passed >= 33 || g_splash.last == 0) {
        g_splash.last = now;
        const int target = g_splash.target.load();
        if (g_splash.shown < target) {
            g_splash.shown += std::max(1, (target - g_splash.shown) / 6);
        } else if (g_splash.shown < std::min(target + 100, 970) && passed > 0 && (now / 500) % 2 == 0 &&
                   (now - passed) / 500 != now / 500) {
            ++g_splash.shown;
        }
        g_splash.shown = std::min(g_splash.shown, 1000);
    }
    if (g_splash.shown != g_splash.stripShows) {
        g_splash.stripShows = g_splash.shown;
        b3ui::LoadStrip(g_splash.strip, g_splash.picture, g_splash.full, g_splash.font, g_splash.shown);
        ++g_splash.stripVersion;
    }
    images[0] = {g_splash.picture.pixels.data(), b3ui::kWidth, b3ui::kHeight, 1, 0, 0, 0, alpha};
    const uint32_t scale = std::max<uint32_t>(100, screenWidth * 100 / b3ui::kWidth);
    images[1] = {g_splash.strip.pixels.data(),
                 b3ui::kLoadWidth,
                 b3ui::kLoadHeight,
                 g_splash.stripVersion,
                 scale,
                 static_cast<int32_t>(screenWidth * b3ui::kLoadX / b3ui::kWidth),
                 static_cast<int32_t>(screenHeight * b3ui::kLoadY / b3ui::kHeight),
                 alpha};
    return 2;
}

extern "C" bool WiinxPortMenuFpsCounter() { return g_settings.fpsCounter && !g_splash.active.load(); }

extern "C" uint32_t WiinxPortMenuStickInvert() {
    return (g_settings.cameraXNormal ? 1u : 0u) | (g_settings.cameraYNormal ? 2u : 0u);
}

// The Wii's wrist strap screen waits for A, behind the splash where the player
// cannot see it: pressed for them.
extern "C" uint64_t WiinxPortMenuRemap(int player, uint64_t held) {
    const uint64_t strap = g_splash.strap.load(std::memory_order_relaxed);
    if (player == 0 && strap != 0 && g_splash.active.load() && g_splash.done.load() == 0) {
        const uint64_t since = NowMs() - strap;
        if (since > kStrapPressFromMs && since < kStrapPressUntilMs && since % 700 < 150) {
            held |= HidNpadButton_A;
        }
    }
    if (player >= 0 && player < 8) {
        held = g_quick.pair[player].apply(held, NowMs());
    }
    return held;
}

// Whatever else might be asking behind the splash: a button takes it away once
// the game has been waiting far longer than it ever does. Nothing on the splash
// asks for one.
extern "C" bool WiinxPortMenuInput(uint64_t held) {
    if (held != 0 && g_splash.active.load() && g_splash.done.load() == 0) {
        if (NowMs() - g_splash.started.load() > 90000) {
            SplashDone("a button");
        }
    }
    b3::SyncSaveApply();
    b3::CheatsApply();
    const b3quick::Turn turn = g_quick.menu.input(held, !g_splash.active.load());
    if (turn.change != 0) {
        Change(g_quick.menu.place().item(), turn.change);
    }
    const b3quick::Place& place = g_quick.menu.place();
    g_quick.shown.store(g_quick.menu.open() ? place.tab * 16 + place.row : -1, std::memory_order_relaxed);
    if (turn.closed) {
        SaveSettings();
    }
    return g_quick.menu.holdsPads();
}

#endif
