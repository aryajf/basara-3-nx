// Drawing for the port's own screens (start menu, settings, update, splash): a
// picture in memory, JPEG pictures, and text from the alpha atlases that
// tools/make-assets.py makes. Nothing of the console here, so it is tested on a
// PC too (tools/tests/frontend/).
#pragma once

#include <cstddef>
#include <cstdio>  // (jpeglib.h needs it)
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <csetjmp>
#include <jpeglib.h>

namespace b3ui {

constexpr int kWidth = 1280, kHeight = 720;

constexpr uint32_t Rgb(uint32_t r, uint32_t g, uint32_t b) { return 0xFF000000u | (b << 16) | (g << 8) | r; }

struct Canvas {
    int width = 0, height = 0;
    std::vector<uint32_t> pixels;  // bytes R, G, B, A
    void resize(int w, int h, uint32_t colour = Rgb(0, 0, 0)) {
        width = w;
        height = h;
        pixels.assign(static_cast<size_t>(w) * h, colour);
    }
};

inline uint32_t Mix(uint32_t under, uint32_t over, uint32_t alpha) {  // alpha 0..255
    uint32_t out = 0xFF000000u;
    for (int shift = 0; shift < 24; shift += 8) {
        const uint32_t a = (under >> shift) & 255u, b = (over >> shift) & 255u;
        out |= ((a * (255u - alpha) + b * alpha + 127u) / 255u) << shift;
    }
    return out;
}

inline void Fill(Canvas& c, int x, int y, int w, int h, uint32_t colour, uint32_t alpha = 255) {
    for (int row = y < 0 ? 0 : y; row < y + h && row < c.height; ++row) {
        for (int col = x < 0 ? 0 : x; col < x + w && col < c.width; ++col) {
            uint32_t& p = c.pixels[static_cast<size_t>(row) * c.width + col];
            p = alpha >= 255 ? colour : Mix(p, colour, alpha);
        }
    }
}

inline void Frame(Canvas& c, int x, int y, int w, int h, int thickness, uint32_t colour) {
    Fill(c, x, y, w, thickness, colour);
    Fill(c, x, y + h - thickness, w, thickness, colour);
    Fill(c, x, y, thickness, h, colour);
    Fill(c, x + w - thickness, y, thickness, h, colour);
}

struct JpegError {
    jpeg_error_mgr manager;
    std::jmp_buf leave;
};

inline bool LoadJpeg(Canvas& c, const unsigned char* data, size_t size) {
    if (size == 0) {
        return false;
    }
    jpeg_decompress_struct info{};
    JpegError error{};
    info.err = jpeg_std_error(&error.manager);
    error.manager.error_exit = [](j_common_ptr p) { std::longjmp(reinterpret_cast<JpegError*>(p->err)->leave, 1); };
    std::vector<unsigned char> row;
    if (setjmp(error.leave)) {
        jpeg_destroy_decompress(&info);
        return false;
    }
    jpeg_create_decompress(&info);
    jpeg_mem_src(&info, data, static_cast<unsigned long>(size));
    jpeg_read_header(&info, TRUE);
    info.out_color_space = JCS_RGB;
    jpeg_start_decompress(&info);
    c.resize(static_cast<int>(info.output_width), static_cast<int>(info.output_height));
    row.resize(info.output_width * 3u);
    while (info.output_scanline < info.output_height) {
        const size_t y = info.output_scanline;
        unsigned char* into = row.data();
        jpeg_read_scanlines(&info, &into, 1);
        for (size_t x = 0; x < info.output_width; ++x) {
            c.pixels[y * info.output_width + x] = Rgb(row[x * 3], row[x * 3 + 1], row[x * 3 + 2]);
        }
    }
    jpeg_finish_decompress(&info);
    jpeg_destroy_decompress(&info);
    return true;
}

// ---------- text: UTF-8, from an atlas of alpha glyphs
struct Glyph {
    int16_t w, h, left, top;
    uint16_t advance, pad;
    uint32_t offset;
    uint32_t code;
};
static_assert(sizeof(Glyph) == 20);

// the character at `at`, which moves past it ('?' for bytes that are not UTF-8)
inline uint32_t Next(const std::string& text, size_t& at) {
    const auto byte = [&](size_t i) { return i < text.size() ? static_cast<unsigned char>(text[i]) : 0u; };
    const uint32_t first = byte(at++);
    const int more = first < 0x80 ? 0 : first >> 5 == 6 ? 1 : first >> 4 == 14 ? 2 : first >> 3 == 30 ? 3 : -1;
    if (more < 0) {
        return '?';
    }
    uint32_t code = more == 0 ? first : first & (0x3Fu >> more);
    for (int i = 0; i < more; ++i) {
        if (byte(at) >> 6 != 2) {
            return '?';
        }
        code = code << 6 | (byte(at++) & 0x3F);
    }
    return code;
}

struct Font {
    int line = 0, ascent = 0;
    std::vector<Glyph> glyphs;  // by code; the first 95 are ASCII 32..126
    const unsigned char* alpha = nullptr;
    size_t alphaSize = 0;
    bool load(const unsigned char* data, size_t size) {
        uint16_t head[4];
        if (size < sizeof(head)) {
            return false;
        }
        std::memcpy(head, data, sizeof(head));
        const size_t records = head[2] * sizeof(Glyph);
        if (head[2] < 95 || size < sizeof(head) + records) {
            return false;
        }
        line = head[0];
        ascent = head[1];
        glyphs.resize(head[2]);
        std::memcpy(glyphs.data(), data + sizeof(head), records);
        alpha = data + sizeof(head) + records;
        alphaSize = size - sizeof(head) - records;
        return true;
    }
    bool has(uint32_t code) const { return glyph(code).code == code; }
    const Glyph& glyph(uint32_t code) const {
        static constexpr Glyph kNone{};
        if (glyphs.empty()) {
            return kNone;
        }
        if (code >= 32 && code <= 126) {
            return glyphs[code - 32];
        }
        size_t from = 95, to = glyphs.size();
        while (from < to) {
            const size_t middle = (from + to) / 2;
            if (glyphs[middle].code < code) {
                from = middle + 1;
            } else {
                to = middle;
            }
        }
        return from < glyphs.size() && glyphs[from].code == code ? glyphs[from] : glyphs['?' - 32];
    }
    int width(const std::string& text) const {
        int total = 0;
        for (size_t at = 0; at < text.size();) {
            total += glyph(Next(text, at)).advance;
        }
        return total;
    }
};

enum class Align { Left, Centre, Right };

inline void Text(Canvas& c, const Font& font, int x, int y, const std::string& text, uint32_t colour,
                 Align align = Align::Left) {
    if (font.alpha == nullptr) {
        return;
    }
    if (align == Align::Centre) {
        x -= font.width(text) / 2;
    } else if (align == Align::Right) {
        x -= font.width(text);
    }
    for (size_t at = 0; at < text.size();) {
        const Glyph& g = font.glyph(Next(text, at));
        if (g.w > 0 && g.h > 0 && static_cast<size_t>(g.offset) + static_cast<size_t>(g.w) * g.h <= font.alphaSize) {
            for (int row = 0; row < g.h; ++row) {
                const int py = y + g.top + row;
                if (py < 0 || py >= c.height) {
                    continue;
                }
                for (int col = 0; col < g.w; ++col) {
                    const int px = x + g.left + col;
                    const uint32_t a = font.alpha[g.offset + static_cast<size_t>(row) * g.w + col];
                    if (a != 0 && px >= 0 && px < c.width) {
                        uint32_t& p = c.pixels[static_cast<size_t>(py) * c.width + px];
                        p = Mix(p, colour, a);
                    }
                }
            }
        }
        x += g.advance;
    }
}

// Words to lines no wider than `width` (a word wider than that is cut).
// Japanese has no spaces: a line may end after any of its characters, but does
// not begin with a full stop, a closing bracket or the like.
inline std::vector<std::string> Wrap(const Font& font, const std::string& text, int width) {
    std::vector<std::string> lines;
    std::string line, word;
    bool space = false;  // one stood before `word`
    const auto flushWord = [&] {
        if (word.empty()) {
            return;
        }
        const std::string joined = line + (space && !line.empty() ? " " : "") + word;
        if (!line.empty() && font.width(joined) > width) {
            lines.push_back(line);
            line = word;
        } else {
            line = joined;
        }
        while (font.width(line) > width) {
            size_t cut = 0;
            for (size_t at = 0; at < line.size();) {
                const size_t before = at;
                Next(line, at);
                if (before != 0 && font.width(line.substr(0, at)) > width) {
                    break;
                }
                cut = at;
            }
            if (cut >= line.size()) {
                break;  // (one character, wider than that by itself)
            }
            lines.push_back(line.substr(0, cut));
            line.erase(0, cut);
        }
        word.clear();
        space = false;
    };
    const auto wide = [](uint32_t code) { return code >= 0x2E80; };
    const auto clings = [](uint32_t code) {
        for (const uint32_t each : {0x3001u, 0x3002u, 0x30FCu, 0xFF09u, 0xFF1Au, 0xFF1Fu, 0x3083u, 0x3085u, 0x3087u,
                                    0x3063u, 0x30A1u, 0x30A3u, 0x30A7u, 0x30E3u, 0x30E5u, 0x30E7u, 0x30C3u}) {
            if (code == each) {
                return true;
            }
        }
        return false;
    };
    uint32_t last = 0;
    for (size_t at = 0; at < text.size();) {
        const size_t from = at;
        const uint32_t code = Next(text, at);
        if (code == ' ' || code == '\n') {
            flushWord();
            space = true;
            if (code == '\n') {
                lines.push_back(line);
                line.clear();
            }
        } else {
            if ((wide(code) || wide(last)) && !clings(code) && last != 0xFF08u) {
                flushWord();
            }
            word += text.substr(from, at - from);
        }
        last = code;
    }
    flushWord();
    if (!line.empty()) {
        lines.push_back(line);
    }
    return lines;
}

// ---------- the pieces of the screens

constexpr uint32_t kInk = Rgb(34, 30, 30), kPaper = Rgb(238, 232, 220), kRed = Rgb(150, 16, 24),
                   kWhite = Rgb(250, 246, 240), kGrey = Rgb(120, 114, 108), kGold = Rgb(236, 178, 60);

// a bar filled to `permille` of its width
inline void Bar(Canvas& c, int x, int y, int w, int h, int permille) {
    Fill(c, x, y, w, h, Rgb(58, 50, 48));
    const int filled = (w - 6) * (permille < 0 ? 0 : permille > 1000 ? 1000 : permille) / 1000;
    Fill(c, x + 3, y + 3, filled, h - 6, kRed);
    Fill(c, x + 3, y + 3, filled, (h - 6) / 3, Rgb(196, 40, 40));
    Frame(c, x, y, w, h, 2, kGold);
}

// The splash's loading bar. tools/make-assets.py draws the picture with the bar
// empty and, apart, the strip of it around the bar with the bar full; what
// changes is made from those two here (the same numbers are in that script).
constexpr int kLoadX = 72, kLoadY = 636, kLoadWidth = 1136, kLoadHeight = 48;  // the strip, on the screen
constexpr int kBarFrom = 83, kBarTo = 1193, kBarMiddle = 660, kPercentRight = 1168;

// The strip for `permille`: the picture, the full bar up to there, a glint at
// its end and the percentage. False (strip untouched) for pictures of another size.
inline bool LoadStrip(Canvas& strip, const Canvas& splash, const Canvas& full, const Font& font, int permille) {
    if (splash.width != kWidth || splash.height != kHeight || full.width != kLoadWidth || full.height != kLoadHeight) {
        return false;
    }
    permille = permille < 0 ? 0 : permille > 1000 ? 1000 : permille;
    const int end = kBarFrom + (kBarTo - kBarFrom) * permille / 1000 - kLoadX;  // (in the strip)
    strip.resize(kLoadWidth, kLoadHeight);
    for (int y = 0; y < kLoadHeight; ++y) {
        uint32_t* into = strip.pixels.data() + static_cast<size_t>(y) * kLoadWidth;
        std::memcpy(into, splash.pixels.data() + static_cast<size_t>(kLoadY + y) * kWidth + kLoadX, kLoadWidth * 4);
        std::memcpy(into, full.pixels.data() + static_cast<size_t>(y) * kLoadWidth, static_cast<size_t>(end) * 4);
    }
    if (permille > 0 && permille < 1000) {
        const int middle = kBarMiddle - kLoadY;
        for (int dy = -20; dy <= 20; ++dy) {
            for (int dx = -30; dx <= 30; ++dx) {
                const int x = end + dx, y = middle + dy;
                if (x < 0 || x >= kLoadWidth || y < 0 || y >= kLoadHeight) {
                    continue;
                }
                // a round glow and a thin streak along the bar
                int light = 0;
                const int far = dx * dx * 2 + dy * dy;
                if (far < 400) {
                    light = 235 * (400 - far) / 400 * (400 - far) / 400;
                }
                if (dy >= -1 && dy <= 1) {
                    const int streak = 200 - (dx < 0 ? -dx : dx) * 200 / 31;
                    light = streak > light ? streak : light;
                }
                if (light > 0) {
                    uint32_t& p = strip.pixels[static_cast<size_t>(y) * kLoadWidth + x];
                    p = Mix(p, Rgb(255, 238, 252), static_cast<uint32_t>(light));
                }
            }
        }
    }
    const std::string number = std::to_string(permille / 10) + "%";
    const int x = kPercentRight - kLoadX, y = kBarMiddle - kLoadY - font.line / 2;
    Text(strip, font, x + 1, y + 2, number, Rgb(20, 6, 30), Align::Right);
    Text(strip, font, x, y, number, kWhite, Align::Right);
    return true;
}

// `over` put into `c` at (left, top)
inline void Paste(Canvas& c, const Canvas& over, int left, int top) {
    for (int y = 0; y < over.height && top + y < c.height; ++y) {
        for (int x = 0; x < over.width && left + x < c.width; ++x) {
            if (left + x >= 0 && top + y >= 0) {
                c.pixels[static_cast<size_t>(top + y) * c.width + left + x] =
                    over.pixels[static_cast<size_t>(y) * over.width + x];
            }
        }
    }
}

// a panel over a darkened menu; returns the y under its title
inline int Panel(Canvas& c, const Font& big, int x, int y, int w, int h, const std::string& title) {
    Fill(c, 0, 0, c.width, c.height, Rgb(0, 0, 0), 120);
    Fill(c, x, y, w, h, kPaper);
    Frame(c, x, y, w, h, 3, kInk);
    Frame(c, x + 8, y + 8, w - 16, h - 16, 1, kGrey);
    Fill(c, x + w / 2 - 190, y + 24, 380, 54, kRed);
    Text(c, big, x + w / 2, y + 24 + (54 - big.line) / 2, title, kWhite, Align::Centre);
    return y + 100;
}

struct Row {
    std::string name, value;
};

constexpr int kSettingsWidth = 880;

// The tabs' names side by side from x to x + w, L and R at the ends.
inline void TabBar(Canvas& c, const Font& font, int x, int y, int w, int h, const std::vector<std::string>& tabs, int tab,
                   uint32_t plain, uint32_t lit, uint32_t box) {
    const int side = 44, count = static_cast<int>(tabs.size());
    int spare = w - 2 * side;  // what the names leave, shared out evenly
    for (const std::string& name : tabs) {
        spare -= font.width(name);
    }
    int from = x + side;
    Text(c, font, x + side / 2, y + (h - font.line) / 2, "L", plain, Align::Centre);
    Text(c, font, x + w - side / 2, y + (h - font.line) / 2, "R", plain, Align::Centre);
    for (int i = 0; i < count; ++i) {
        const int to = from + font.width(tabs[i]) + spare / count;
        if (i == tab) {
            Fill(c, from + 2, y, to - from - 4, h, box);
        }
        Text(c, font, (from + to) / 2, y + (h - font.line) / 2, tabs[i], i == tab ? lit : plain, Align::Centre);
        from = to;
    }
    Fill(c, x, y + h, w, 2, box);
}

inline void SettingsScreen(Canvas& c, const Font& small, const Font& big, const std::string& title,
                           const std::string& keys, const std::vector<std::string>& tabs, int tab,
                           const std::vector<Row>& rows, int selected, const std::string& note) {
    const int x = 200, w = kSettingsWidth, top = 70, h = 580;
    int y = Panel(c, big, x, top, w, h, title);
    TabBar(c, small, x + 40, y, w - 80, 44, tabs, tab, kInk, kWhite, kInk);
    y += 62;
    for (size_t i = 0; i < rows.size(); ++i) {
        const bool lit = static_cast<int>(i) == selected;
        if (lit) {
            Fill(c, x + 40, y, w - 80, 44, kRed);
        }
        const uint32_t colour = lit ? kWhite : kInk;
        Text(c, big, x + 64, y + (44 - big.line) / 2, rows[i].name, colour);
        Text(c, big, x + w - 64, y + (44 - big.line) / 2, rows[i].value, colour, Align::Right);
        y += 46;  // (six rows and a note fit the panel)
    }
    for (const std::string& line : Wrap(small, note, w - 80)) {
        Text(c, small, x + w / 2, y + 10, line, kGrey, Align::Centre);
        y += small.line;
    }
    Text(c, small, x + w / 2, top + h - 44, keys, kInk, Align::Centre);
}

// The menu over the running game: a picture of its own, blended over the frame.
constexpr int kQuickWidth = 800, kQuickHeight = 500;

inline void QuickScreen(Canvas& c, const Font& small, const Font& big, const std::string& title,
                        const std::vector<std::string>& tabs, int tab,
                        const std::vector<Row>& rows, int selected, const std::string& note) {
    c.resize(kQuickWidth, kQuickHeight, Rgb(18, 14, 18));
    Frame(c, 0, 0, kQuickWidth, kQuickHeight, 2, kGold);
    Fill(c, 2, 2, kQuickWidth - 4, 52, kRed);
    Text(c, big, kQuickWidth / 2, 2 + (52 - big.line) / 2, title, kWhite, Align::Centre);
    TabBar(c, small, 16, 62, kQuickWidth - 32, 38, tabs, tab, Rgb(206, 198, 188), kWhite, Rgb(96, 14, 22));
    int y = 112;
    for (size_t i = 0; i < rows.size(); ++i) {
        const bool lit = static_cast<int>(i) == selected;
        if (lit) {
            Fill(c, 16, y, kQuickWidth - 32, 44, Rgb(96, 14, 22));
            Fill(c, 16, y, 5, 44, kGold);
        }
        const uint32_t colour = lit ? kWhite : Rgb(206, 198, 188);
        Text(c, small, 36, y + (44 - small.line) / 2, rows[i].name, colour);
        Text(c, small, kQuickWidth - 36, y + (44 - small.line) / 2,
             lit && !rows[i].value.empty() ? "< " + rows[i].value + " >" : rows[i].value, lit ? kGold : colour, Align::Right);
        y += 48;
    }
    y += 4;
    for (const std::string& line : Wrap(small, note, kQuickWidth - 60)) {
        Text(c, small, kQuickWidth / 2, y, line, Rgb(170, 162, 152), Align::Centre);
        y += small.line;
    }
}

// permille < 0: no bar
inline void UpdateScreen(Canvas& c, const Font& small, const Font& big, const std::string& title,
                         const std::string& message, int permille,
                         const std::string& hint) {
    const int x = 220, w = 840;
    int y = Panel(c, big, x, 130, w, 460, title) + 20;
    for (const std::string& line : Wrap(small, message, w - 100)) {
        Text(c, small, x + w / 2, y, line, kInk, Align::Centre);
        y += small.line + 6;
    }
    if (permille >= 0) {
        Bar(c, x + 80, 440, w - 160, 30, permille);
        Text(c, small, x + w / 2, 478, std::to_string(permille / 10) + "%", kInk, Align::Centre);
    }
    Text(c, small, x + w / 2, 130 + 460 - 44, hint, kInk, Align::Centre);
}

}  // namespace b3ui
