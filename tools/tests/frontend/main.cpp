// The start menu's drawing and the reading of GitHub's answer, on the PC.
// Writes the screens as PPM pictures into argv[2]; argv[1]: the assets folder.
#include <cstdio>
#include <cstdlib>
#include <string>

#include "basara3_quick.inc"
#include "basara3_release.inc"
#include "basara3_ui.inc"

static int failures = 0;
#define CHECK(x) \
    do {         \
        if (!(x)) { std::printf("GAGAL baris %d: %s\n", __LINE__, #x); ++failures; } \
    } while (0)

static std::vector<unsigned char> Read(const std::string& path) {
    std::vector<unsigned char> out;
    if (FILE* f = std::fopen(path.c_str(), "rb")) {
        int c;
        while ((c = std::fgetc(f)) != EOF) out.push_back(static_cast<unsigned char>(c));
        std::fclose(f);
    }
    return out;
}

static void Save(const b3ui::Canvas& c, const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "wb");
    std::fprintf(f, "P6\n%d %d\n255\n", c.width, c.height);
    for (const uint32_t p : c.pixels) {
        std::fputc(p & 255, f); std::fputc((p >> 8) & 255, f); std::fputc((p >> 16) & 255, f);
    }
    std::fclose(f);
}

// the menu over the game: + and - together, and what the game sees of them
static void QuickButtons() {
    using namespace b3quick;
    CHECK(Known(kFpsLock, 45) == 0 && Step(kFpsLock, 0, 1) == kFpsAuto && Step(kFpsLock, kFpsAuto, 1) == 30 && Step(kFpsLock, 0, -1) == 60);
    CHECK(Known(kHandheld, 0) == 720 && Known(kDocked, 900) == 900 && Known(kDocked, 480) == 1080);
    CHECK(Step(kDocked, 1080, 1) == 900 && Step(kDocked, 1080, -1) == 540 && Step(kHandheld, 480, 1) == 720);
    PairFilter f;
    CHECK(f.apply(kPlus | kA, 1000) == kA && f.apply(kPlus, 1033) == 0);  // held back at first
    CHECK(f.apply(kPlus, 1070) == kPlus && f.apply(kPlus, 5000) == kPlus && f.apply(0, 5016) == 0);
    CHECK(f.apply(kMinus, 6000) == 0 && f.apply(0, 6033) == kMinus);  // a tap comes right after
    CHECK(f.apply(0, 6066) == kMinus && f.apply(0, 6100) == 0);
    CHECK(f.apply(kPlus, 7000) == 0 && f.apply(kPlus | kMinus | kB, 7033) == kB);  // together: never seen
    CHECK(f.apply(kPlus, 7200) == 0 && f.apply(kPlus, 7400) == 0 && f.apply(0, 7416) == 0 && f.apply(0, 7450) == 0);
    CHECK(f.apply(kPlus, 8000) == 0 && f.apply(kPlus, 8100) == kPlus);  // and as before afterwards
    f.apply(0, 9000);

    // the automatic frame rate: `seconds` of frames that take `at60` ms when
    // free, `work` of it on the game's thread
    AutoRate r;
    const auto play = [&r](int seconds, float at60, float work) {
        for (float t = 0; t < static_cast<float>(seconds) * 1000.0f;) {
            const float ms = r.rate() == 30 ? 33.33f : at60;
            r.frame(ms, work);
            t += ms;
        }
        return r.rate();
    };
    CHECK(play(20, 16.7f, 12.0f) == 60 && play(1, 25.0f, 22.0f) == 60);  // (one bad second is nothing)
    CHECK(play(2, 16.7f, 12.0f) == 60 && play(4, 25.0f, 22.0f) == 30);
    CHECK(play(60, 25.0f, 22.0f) == 30 && play(2, 16.7f, 11.0f) == 30 && play(3, 16.7f, 11.0f) == 60);
    CHECK(play(4, 25.0f, 11.0f) == 30);   // too early (the renderer is what is slow) ...
    CHECK(play(3, 25.0f, 11.0f) == 30 && play(3, 16.7f, 11.0f) == 60);  // ... so the next try takes longer
    CHECK(play(40, 16.7f, 11.0f) == 60 && play(4, 25.0f, 20.0f) == 30);
    CHECK(play(5, 16.7f, 11.0f) == 60);   // and it held: as at first
    play(4, 25.0f, 20.0f);
    CHECK(r.rate() == 30 && play(120, 25.0f, 0.0f) == 30);  // work not known: stays
    r.reset();
    r.frame(5000.0f, 10.0f); r.frame(900.0f, 10.0f); r.frame(900.0f, 10.0f);  // loading
    CHECK(play(3, 16.7f, 12.0f) == 60);

    Menu m;
    CHECK(!m.input(kPlus, true).closed && !m.open() && !m.holdsPads());
    m.input(kBoth, false);
    CHECK(!m.open());  // (behind the splash)
    m.input(0, true);
    m.input(kPlus, true);
    m.input(kBoth, true);
    CHECK(m.open() && m.holdsPads() && m.row() == Fps);
    CHECK(!m.input(kBoth, true).closed && m.input(0, true).change == 0);
    CHECK(m.input(kA, true).change == 1 && m.input(kA, true).change == 0);  // once a press
    m.input(0, true);
    m.input(1u << 13, true);  // up, round to the last
    CHECK(m.row() == Close && m.input(kLeft, true).change == 0 && m.open());
    m.input(0, true);
    m.input(1u << 19, true);
    m.input(0, true);
    m.input(1u << 15, true);
    CHECK(m.row() == FpsLock && m.input(1u << 16, true).change == -1);
    m.input(0, true);
    CHECK(m.input(kB, true).closed && !m.open() && m.holdsPads());  // the game does not see that B
    m.input(kB | 1u << 20, true);
    CHECK(m.holdsPads());
    m.input(1u << 20, true);  // (a stick alone does not keep it)
    CHECK(!m.holdsPads());
    m.input(kBoth, true);
    m.input(0, true);
    CHECK(m.open() && m.input(kBoth, true).closed && !m.open());
}

int main(int, char** argv) {
    const std::string assets = argv[1], out = argv[2];
    using namespace b3ui;
    const auto smallData = Read(assets + "/font_small.bin"), bigData = Read(assets + "/font_big.bin");
    Font small, big;
    CHECK(small.load(smallData.data(), smallData.size()));
    CHECK(big.load(bigData.data(), bigData.size()));
    Canvas menu, splash;
    const auto menuData = Read(assets + "/menu1.jpg"), splashData = Read(assets + "/splash.jpg");
    CHECK(LoadJpeg(menu, menuData.data(), menuData.size()) && menu.width == kWidth && menu.height == kHeight);
    CHECK(LoadJpeg(splash, splashData.data(), splashData.size()) && splash.width == kWidth);
    const unsigned char junk[] = {0xFF, 0xD8, 1, 2, 3};
    Canvas bad;
    CHECK(!LoadJpeg(bad, junk, sizeof(junk)) && !LoadJpeg(bad, junk, 0));

    Canvas c = menu;
    SettingsScreen(c, small, big,
                   {{"Tampilkan FPS", "Hidup"}, {"Kunci FPS", "Mati"}, {"Resolusi dinamis", "Hidup"}, {"Resolusi handheld", "720p"},
                    {"Resolusi docked", "1080p"}, {"Kamera kiri-kanan", "Normal"}, {"Kamera atas-bawah", "Normal"},
                    {"Getaran", "Hidup"}, {"Kekuatan getaran", "50%"}, {"Musik menu", "Hidup"}, {"Kembali", ""}},
                   1, "Hidup: resolusi turun sebentar dari pilihan di bawah saat GPU kewalahan.");
    Save(c, out + "/settings.ppm");
    Canvas quick;
    QuickScreen(quick, small, big,
                {{"Tampilkan FPS", "Hidup"}, {"Kunci FPS", "Mati"}, {"Resolusi dinamis", "Hidup"}, {"Resolusi handheld", "720p"},
                 {"Resolusi docked", "1080p"}, {"Getaran", "Hidup"}, {"Kekuatan getaran", "50%"}, {"Tutup", ""}},
                1, "Hidup: resolusi turun sebentar dari pilihan di bawah saat GPU kewalahan.");
    CHECK(quick.width == kQuickWidth && quick.height == kQuickHeight);
    Save(quick, out + "/quick.ppm");
    QuickButtons();
    c = menu;
    UpdateScreen(c, small, big, "Versi baru tersedia: v0.2.0 (terpasang v0.1.0), 75 MB.\nPasang sekarang?", -1,
                 "A: pasang    B: nanti saja");
    Save(c, out + "/update.ppm");
    c = menu;
    UpdateScreen(c, small, big, "Mengunduh v0.2.0... Jangan matikan Switch.", 437, "B: kembali");
    Save(c, out + "/download.ppm");
    const auto fillData = Read(assets + "/splashfill.jpg"), serifData = Read(assets + "/font_splash.bin");
    Canvas full, strip;
    Font serif;
    CHECK(LoadJpeg(full, fillData.data(), fillData.size()) && full.width == kLoadWidth && full.height == kLoadHeight);
    CHECK(serif.load(serifData.data(), serifData.size()));
    for (const int permille : {-5, 0, 20, 640, 999, 1000, 5000}) {  // (and past both ends)
        CHECK(LoadStrip(strip, splash, full, serif, permille));
    }
    CHECK(!LoadStrip(strip, menu, menu, serif, 500));  // (a full bar of the wrong size)
    CHECK(LoadStrip(strip, splash, full, serif, 720));
    c = splash;
    Paste(c, strip, kLoadX, kLoadY);
    Paste(c, strip, -20, kHeight - 10);  // (partly outside)
    c = splash;
    Paste(c, strip, kLoadX, kLoadY);
    Save(c, out + "/splash.ppm");
    // text far outside the picture, a word wider than the panel
    Text(c, big, -5000, -5000, "x", kInk);
    Text(c, big, 5000, 5000, "x", kInk);
    CHECK(Wrap(small, std::string(400, 'W'), 300).size() > 5);

    const std::string body = R"({"url":"u","tag_name":"v0.2.0","draft":false,"n":null,"author":{"login":"a"},
      "assets":[{"name":"notes.txt","url":"no","size":1},
        {"name":"basara3-nx.nro","url":"https://api.github.com/assets/7","size":78272709,"digest":"sha256:abc"}],
      "body":"line\nnext \u00e9 \"quoted\""})";
    b3release::Release r;
    CHECK(b3release::Read(body, r));
    CHECK(r.tag == "v0.2.0" && r.assetName == "basara3-nx.nro" && r.size == 78272709 && r.sha256 == "abc");
    CHECK(r.assetUrl == "https://api.github.com/assets/7");
    CHECK(!b3release::Read("{\"message\":\"Not Found\"}", r));
    CHECK(!b3release::Read("<html>", r));
    CHECK(!b3release::Read(body.substr(0, body.size() / 2), r));
    CHECK(!b3release::Read(std::string(100000, '['), r));
    CHECK(b3release::Newer("v0.2.0", "0.1.0") && b3release::Newer("v0.1.10", "0.1.9"));
    CHECK(b3release::Newer("v1.0", "0.9.9") && b3release::Newer("v0.1.0.1", "0.1.0"));
    CHECK(!b3release::Newer("v0.1.0", "0.1.0") && !b3release::Newer("v0.0.9", "0.1.0"));
    const std::string ini = "\xEF\xBB\xBF# komentar\r\ntoken = github_pat_AB_12 \r\nrepo=\"a/b\"\r\n";
    CHECK(b3release::Setting(ini, "token") == "github_pat_AB_12");
    CHECK(b3release::Setting(ini, "repo") == "a/b");
    CHECK(b3release::Setting("token =\n", "token").empty() && b3release::Setting(ini, "tok").empty());
    std::printf(failures ? "%d GAGAL\n" : "semua lolos\n", failures);
    return failures != 0;
}
