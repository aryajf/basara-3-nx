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

// ---------- text: ASCII 32..126 from an atlas of alpha glyphs
struct Glyph {
    int16_t w, h, left, top;
    uint16_t advance, pad;
    uint32_t offset;
};
static_assert(sizeof(Glyph) == 16);

struct Font {
    int line = 0, ascent = 0;
    Glyph glyphs[95]{};
    const unsigned char* alpha = nullptr;
    size_t alphaSize = 0;
    bool load(const unsigned char* data, size_t size) {
        if (size < 4 + sizeof(glyphs)) {
            return false;
        }
        uint16_t head[2];
        std::memcpy(head, data, 4);
        line = head[0];
        ascent = head[1];
        std::memcpy(glyphs, data + 4, sizeof(glyphs));
        alpha = data + 4 + sizeof(glyphs);
        alphaSize = size - 4 - sizeof(glyphs);
        return true;
    }
    const Glyph& glyph(char ch) const {
        const unsigned char u = static_cast<unsigned char>(ch);
        return glyphs[u >= 32 && u <= 126 ? u - 32 : '?' - 32];
    }
    int width(const std::string& text) const {
        int total = 0;
        for (const char ch : text) {
            total += glyph(ch).advance;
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
    for (const char ch : text) {
        const Glyph& g = font.glyph(ch);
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

// words to lines no wider than `width` (a word wider than that is cut)
inline std::vector<std::string> Wrap(const Font& font, const std::string& text, int width) {
    std::vector<std::string> lines;
    std::string line, word;
    const auto flushWord = [&] {
        if (word.empty()) {
            return;
        }
        if (!line.empty() && font.width(line + " " + word) > width) {
            lines.push_back(line);
            line.clear();
        }
        line += line.empty() ? word : " " + word;
        while (font.width(line) > width && line.size() > 1) {
            size_t cut = line.size() - 1;
            while (cut > 1 && font.width(line.substr(0, cut)) > width) {
                --cut;
            }
            lines.push_back(line.substr(0, cut));
            line.erase(0, cut);
        }
        word.clear();
    };
    for (const char ch : text) {
        if (ch == ' ' || ch == '\n') {
            flushWord();
            if (ch == '\n') {
                lines.push_back(line);
                line.clear();
            }
        } else {
            word += ch;
        }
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

inline void SettingsScreen(Canvas& c, const Font& small, const Font& big, const std::vector<Row>& rows, int selected,
                           const std::string& note) {
    const int x = 250, w = 780, top = 40, h = 640;
    int y = Panel(c, big, x, top, w, h, "Settings");
    for (size_t i = 0; i < rows.size(); ++i) {
        const bool lit = static_cast<int>(i) == selected;
        if (lit) {
            Fill(c, x + 40, y, w - 80, 38, kRed);
        }
        const uint32_t colour = lit ? kWhite : kInk;
        Text(c, big, x + 64, y + (38 - big.line) / 2, rows[i].name, colour);
        Text(c, big, x + w - 64, y + (38 - big.line) / 2, rows[i].value, colour, Align::Right);
        y += 38;  // (eleven rows and a note fit the panel)
    }
    for (const std::string& line : Wrap(small, note, w - 80)) {
        Text(c, small, x + w / 2, y + 10, line, kGrey, Align::Centre);
        y += small.line;
    }
    Text(c, small, x + w / 2, top + h - 44, "Atas/Bawah: pilih    Kiri/Kanan/A: ubah    B: kembali", kInk, Align::Centre);
}

// The menu over the running game: a picture of its own, blended over the frame.
constexpr int kQuickWidth = 660, kQuickHeight = 564;

inline void QuickScreen(Canvas& c, const Font& small, const Font& big, const std::vector<Row>& rows, int selected,
                        const std::string& note) {
    c.resize(kQuickWidth, kQuickHeight, Rgb(18, 14, 18));
    Frame(c, 0, 0, kQuickWidth, kQuickHeight, 2, kGold);
    Fill(c, 2, 2, kQuickWidth - 4, 52, kRed);
    Text(c, big, kQuickWidth / 2, 2 + (52 - big.line) / 2, "Menu Port", kWhite, Align::Centre);
    int y = 68;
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
inline void UpdateScreen(Canvas& c, const Font& small, const Font& big, const std::string& message, int permille,
                         const std::string& hint) {
    const int x = 220, w = 840;
    int y = Panel(c, big, x, 130, w, 460, "Update game") + 20;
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
