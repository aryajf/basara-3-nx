// The start menu's drawing and the reading of GitHub's answer, on the PC.
// Writes the screens as PPM pictures into argv[2]; argv[1]: the assets folder.
#include <cstdio>
#include <cstdlib>
#include <string>

#include "basara3_quick.inc"
#include "basara3_release.inc"
#include "basara3_resolution.inc"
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

    Menu m;
    CHECK(!m.input(kPlus, true).closed && !m.open() && !m.holdsPads());
    m.input(kBoth, false);
    CHECK(!m.open());  // (behind the splash)
    m.input(0, true);
    m.input(kPlus, true);
    m.input(kBoth, true);
    CHECK(m.open() && m.holdsPads() && m.place().item() == Fps);
    CHECK(!m.input(kBoth, true).closed && m.input(0, true).change == 0);
    CHECK(m.input(kA, true).change == 1 && m.input(kA, true).change == 0);  // once a press
    m.input(0, true);
    m.input(1u << 13, true);  // up, round to the last
    CHECK(m.place().item() == Close && m.input(kLeft, true).change == 0 && m.open());
    m.input(0, true);
    m.input(1u << 19, true);
    m.input(0, true);
    m.input(1u << 15, true);
    CHECK(m.place().item() == Music && m.input(1u << 16, true).change == -1);
    m.input(0, true);
    // the tabs: L/ZL back, R/ZR on, round both ends, always at their first row
    CHECK(m.input(1u << 7, true).change == 0 && m.place().tab == 1 && m.place().item() == Dynamic);
    m.input(0, true);
    m.input(1u << 8, true);
    m.input(0, true);
    m.input(1u << 6, true);
    CHECK(m.place().tab == kTabCount - 1 && m.place().item() == Language0);
    m.input(0, true);
    m.input(1u << 9, true);
    CHECK(m.place().tab == 0 && m.open());
    m.input(0, true);
    for (const Tab& tab : kTabs) {
        CHECK(tab.count <= 6 && tab.items[tab.count - 1] == Close);
    }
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
    const auto menuData = Read(assets + "/menu1.jpg"), splashData = Read(assets + "/splash0.jpg");
    CHECK(LoadJpeg(menu, menuData.data(), menuData.size()) && menu.width == kWidth && menu.height == kHeight);
    CHECK(LoadJpeg(splash, splashData.data(), splashData.size()) && splash.width == kWidth);
    const unsigned char junk[] = {0xFF, 0xD8, 1, 2, 3};
    Canvas bad;
    CHECK(!LoadJpeg(bad, junk, sizeof(junk)) && !LoadJpeg(bad, junk, 0));

    // every text of every language: glyphs for all of it, and room for it
    using namespace b3text;
    const auto say = [](Id id, int l) { return std::string(Of(id, l)); };
    Canvas c, quick;
    for (int l = 0; l < kLanguages; ++l) {
        for (int i = 0; i < static_cast<int>(Id::kCount); ++i) {
            const std::string text = say(static_cast<Id>(i), l);
            CHECK(!text.empty());
            for (size_t at = 0; at < text.size();) {
                const uint32_t code = Next(text, at);
                CHECK(code == '\n' || (small.has(code) && big.has(code)));
            }
        }
        std::vector<std::string> tabs;
        int wide = 0;
        for (const b3quick::Tab& tab : b3quick::kTabs) {
            tabs.push_back(say(tab.name, l));
            wide += small.width(tabs.back()) + 12;
        }
        CHECK(wide <= kQuickWidth - 32 - 88);
        const std::string on = say(Id::On, l), off = say(Id::Off, l);
        const std::vector<Row> cheats = {{say(Id::Health, l), on}, {say(Id::Basara, l), off}, {say(Id::Drive, l), off},
                                         {say(Id::OneHit, l), on}, {say(Id::Money, l), off}, {say(Id::Back, l), ""}};
        std::vector<Row> all = cheats;
        for (const Id id : {Id::Fps, Id::Music, Id::Dynamic, Id::Rumble}) {
            all.push_back({say(id, l), off});
        }
        for (const Id id : {Id::Handheld, Id::Docked, Id::Strength}) {
            all.push_back({say(id, l), "1080p"});
        }
        for (const Id id : {Id::CameraX, Id::CameraY}) {
            all.push_back({say(id, l), say(Id::Inverted, l)});
        }
        for (const Row& row : all) {
            CHECK(big.width(row.name) + big.width(row.value) + 24 <= kSettingsWidth - 128);
            CHECK(small.width(row.name) + small.width("< " + row.value + " >") + 24 <= kQuickWidth - 72);
        }
        CHECK(small.width(say(Id::Keys, l)) <= kSettingsWidth - 40);
        for (const Id id : {Id::Settings, Id::Update}) {
            CHECK(big.width(say(id, l)) <= 370);
        }
        for (const Id id : {Id::NoteMusic, Id::NoteDynamic, Id::NoteOneHit, Id::NoteMoney, Id::NoteLanguage, Id::NoteStart,
                            Id::NoteRunning, Id::NoteGauge, Id::NoteHealth}) {
            CHECK(Wrap(small, say(id, l), kSettingsWidth - 80).size() <= 2);
            CHECK(Wrap(small, say(id, l), kQuickWidth - 60).size() <= 2);
        }
        const std::string code = kCodes[l];
        c = menu;
        SettingsScreen(c, small, big, say(Id::Settings, l), say(Id::Keys, l), tabs, 3, cheats, 3, say(Id::NoteOneHit, l));
        Save(c, out + "/settings_" + code + ".ppm");
        QuickScreen(quick, small, big, say(Id::PortMenu, l), tabs, 3, cheats, 2, say(Id::NoteRunning, l));
        CHECK(quick.width == kQuickWidth && quick.height == kQuickHeight);
        Save(quick, out + "/quick_" + code + ".ppm");
        c = menu;
        UpdateScreen(c, small, big, say(Id::Update, l), Fill(say(Id::Available, l), {"v0.2.0", "0.1.2", "91"}), -1,
                     say(Id::KeysAvailable, l));
        Save(c, out + "/update_" + code + ".ppm");
    }
    CHECK(Language("ru") == 3 && Language("") == 0 && Language("xx") == 0);
    CHECK(Fill("{0} {1} {2} {", {"a", "{0}"}) == "a {0} {2} {");
    CHECK(small.width("\xFF\xE3\x81") > 0);  // (broken UTF-8)
    QuickButtons();
    c = menu;
    UpdateScreen(c, small, big, "Update game", "Mengunduh v0.2.0... Jangan matikan Switch.", 437, "B: kembali");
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
    CHECK(Wrap(small, "\xE3\x81\x82", 1).size() == 1);  // (one character wider than the line)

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
    // the resolution: a menu the GPU cannot do in full, met again and again
    b3res::Chooser res;
    int downs = 0, menuSlow = 0;
    for (int block = 0; block < 600; ++block) {
        const bool heavy = block % 20 < 8;  // (8 blocks of menu, 12 of play)
        const int before = res.step;
        const bool slow = heavy && before < 3;
        res.block(slow ? 21000 : 16700, slow ? 12000 : 400, 3);
        downs += res.step > before;
        menuSlow += slow;
        CHECK(res.step >= 0 && res.step <= 3);
    }
    CHECK(downs <= 5 && menuSlow <= 5);
    for (int block = 0; block < 300; ++block) res.block(30000, 400, 3);  // (slow by the CPU: no reason to go down)
    CHECK(res.step == 0);
    CHECK(res.block(18000, 2500, 3) == 0 && res.block(18000, 2500, 3) == 1);  // (a short wait: one step, after two)

    std::printf(failures ? "%d GAGAL\n" : "semua lolos\n", failures);
    return failures != 0;
}
