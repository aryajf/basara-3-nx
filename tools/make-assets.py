#!/usr/bin/env python3
"""Start menu, splash, font and icon of the port, from the pictures in the repo root.

    python3 tools/make-assets.py <repo> <game build dir>

Reads main-menu.webp, main-menu.mp3, splashscreen.jpg and cover-art.webp (Capcom's art: never
committed). Writes into <game>/assets/ the pictures the natives draw, into
<game>/native/basara3_assets.cpp the table that links them into the NRO, and
<repo>/switch/basara3-nx/icon.jpg. Without the pictures it writes an empty
table: the game then starts straight away, as before.

Needs python3-pil (apt), fonts-dejavu-core, fonts-noto-cjk.
"""
import hashlib
import multiprocessing
import os
import re
import shutil
import struct
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont, ImageOps

SCREEN = (1280, 720)
# main-menu.webp as delivered (1672x941): where things are in it. The picture
# shows "Start game" lit; every other state is made from that one.
ART = (1672, 941)
VERSION_BOX = (24, 8, 300, 46)          # "Port by Javscode v0.1.1"
BUTTONS = [  # (brush box, text-and-icon box)
    ((88, 180, 722, 299), (90, 184, 552, 296)),
    ((112, 304, 618, 396), (150, 312, 442, 386)),
    ((84, 404, 668, 501), (150, 416, 528, 492)),
    ((104, 505, 574, 607), (150, 522, 362, 584)),
]
# the outline of the icon on "Start game"
START_ICON = [(145, 189), (166, 210), (164, 219), (178, 221), (197, 240), (177, 260), (164, 254), (166, 269),
              (145, 292), (123, 269), (124, 255), (111, 263), (92, 240), (111, 220), (125, 219), (124, 209)]
LETTERS_X = 210  # where its lettering begins, right of the icon
FONTS = [
    "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
]
SERIF = "/usr/share/fonts/truetype/dejavu/DejaVuSerif%s.ttf"
SERIF_FONTS = {  # (the build PC's Georgia when it has it)
    name: ["/mnt/c/Windows/Fonts/%s.ttf" % windows, SERIF % dejavu, FONTS[0]]
    for name, windows, dejavu in (("plain", "georgia", ""), ("bold", "georgiab", "-Bold"),
                                  ("italic", "georgiai", "-Italic"), ("bolditalic", "georgiaz", "-BoldItalic"))
}
CJK = "/usr/share/fonts/opentype/noto/NotoS%sCJK-%s.ttc"  # (its first face is the Japanese one)
HAND_FONTS = ["/mnt/c/Windows/Fonts/Inkfree.ttf"] + FONTS


def font(paths, size):
    for p in paths:
        if os.path.exists(p):
            return ImageFont.truetype(p, size)
    raise SystemExit("tidak ada font: apt install fonts-dejavu-core")


def clamp01(v):
    return 0.0 if v < 0 else 1.0 if v > 1 else v


def brush_to_grey(img, box, textbox):
    """The lit button, unlit: its red paint turns grey, its white lettering dark."""
    px = img.load()
    x0, y0, x1, y1 = box
    red = Image.new("L", (x1 - x0, y1 - y0))
    rp = red.load()
    for y in range(y0, y1):
        for x in range(x0, x1):
            r, g, b = px[x, y]
            rp[x - x0, y - y0] = 255 if r - max(g, b) > 45 else 0
    # the paint with its holes (the lettering) closed; a margin first, or the
    # filters fill up to the box's own edges and leave straight lines
    wide = ImageOps.expand(red, 24, 0).filter(ImageFilter.MaxFilter(17)).filter(ImageFilter.MinFilter(19))
    # (letters are looked for well inside the paint only: the pale pixels at
    # its ragged edge are paper, and turning them dark drew dashes along it)
    inside = wide.filter(ImageFilter.MinFilter(13)).crop((24, 24, 24 + red.width, 24 + red.height)).load()
    tx0, ty0, tx1, ty1 = textbox
    paper = paper_colour(img, box)
    # the icon, a cross of four diamonds: unlit it is a dark glyph with light
    # lines in it, like the other buttons' icons - not a dark box
    scale = 4
    icon = Image.new("L", ((x1 - x0) * scale, (y1 - y0) * scale), 0)
    ImageDraw.Draw(icon).polygon(
        [((ix - x0) * scale, (iy - y0) * scale) for ix, iy in START_ICON], fill=255)
    icon = icon.resize((x1 - x0, y1 - y0), Image.LANCZOS).load()
    for y in range(y0, y1):
        for x in range(x0, x1):
            r, g, b = px[x, y]
            top = max(r, 1)
            red = r - max(g, b) > 0.15 * top + 6
            # how much of the pixel is paint: red paint has next to no green
            a = clamp01((paper[1] - g) / (paper[1] - 25.0)) if red else 0.0
            in_icon = icon[x - x0, y - y0] / 255.0
            if in_icon > 0:
                white = clamp01((g - 30) / 190.0)
                ink = 30 + r * 0.17  # (the facets stay visible)
                glyph = ink * (1 - white) + 232 * white
                flat = [c * (1 - a) + (125 + r * 0.3) * a for c in (r, g, b)]
                px[x, y] = tuple(int(v * (1 - in_icon) + glyph * in_icon) for v in flat)
                continue
            letter = inside[x - x0, y - y0] and max(tx0, LETTERS_X) <= x < tx1 and ty0 <= y < ty1
            k = clamp01((g - 40) / 180.0) if letter and (r * 3 + g * 6 + b) / 10.0 > 90 else 0.0
            if a <= 0 and k <= 0:
                continue
            # light grey with the stroke's own shading, as the unlit strokes are
            grey = 78 + r * 0.66
            out = []
            for i, c in enumerate((r, g, b)):
                under = paper[i] if red else c
                v = under * (1 - a) + (grey * 0.85 + paper[i] * 0.15) * a
                out.append(int(v * (1 - k) + 36 * k))
            px[x, y] = tuple(out)


def brush_to_red(img, box, textbox):
    """An unlit button, lit: grey paint turns red, dark lettering white."""
    px = img.load()
    x0, y0, x1, y1 = box
    tx0, ty0, tx1, ty1 = textbox
    paper = paper_colour(img, box)
    paper_lum = (paper[0] * 3 + paper[1] * 6 + paper[2]) / 10.0
    cover = Image.new("L", (x1 - x0, y1 - y0))
    cp = cover.load()
    for y in range(y0, y1):
        for x in range(x0, x1):
            r, g, b = px[x, y]
            lum = (r * 3 + g * 6 + b) / 10.0
            cp[x - x0, y - y0] = int(255 * clamp01((paper_lum - 14 - lum) / 32.0))
    cover = cover.filter(ImageFilter.MedianFilter(5)).load()
    for y in range(y0, y1):
        for x in range(x0, x1):
            r, g, b = px[x, y]
            lum = (r * 3 + g * 6 + b) / 10.0
            letter = tx0 <= x < tx1 and ty0 <= y < ty1
            k = clamp01((135 - lum) / 45.0) if letter else 0.0
            a = max(cover[x - x0, y - y0] / 255.0, k)
            if a <= 0:
                continue
            shade = clamp01((lum - 60) / 150.0)
            red = (72 + shade * 122, 2 + shade * 8, 8 + shade * 14)
            out = []
            for i, c in enumerate((r, g, b)):
                v = c * (1 - a) + red[i] * a
                out.append(int(v * (1 - k) + (250, 246, 240)[i] * k))
            px[x, y] = tuple(out)


def paper_colour(img, box):
    """The background near a button: the brightest tenth of a margin around it."""
    x0, y0, x1, y1 = box
    crop = img.crop((max(x0 - 60, 0), y0, max(x0 - 4, 4), y1))
    pix = sorted(crop.getdata(), key=sum, reverse=True)
    top = pix[: max(len(pix) // 3, 1)]
    return tuple(sum(p[i] for p in top) // len(top) for i in range(3))


def version_line(img, version):
    """The version written in the picture is replaced by the build's own."""
    x0, y0, x1, y1 = VERSION_BOX
    patch = img.crop((x0, y1 + 14, x1, y1 + 14 + (y1 - y0)))
    mask = Image.new("L", patch.size, 0)
    ImageDraw.Draw(mask).rectangle((5, 3, patch.width - 6, patch.height - 4), fill=255)
    img.paste(patch, (x0, y0), mask.filter(ImageFilter.GaussianBlur(3)))
    d = ImageDraw.Draw(img)
    f = font(HAND_FONTS, 26)
    d.text((x0 + 8, y0 + 3), "Port by Javscode   v" + version, font=f, fill=(28, 28, 30),
           stroke_width=1, stroke_fill=(28, 28, 30))


# ---------- the loading screen (the design: splashscreen-design.jpg)
# The same numbers are in native/basara3_ui.inc: the strip that changes, the
# bar's inside and where the percentage ends.
STRIP = (72, 636, 72 + 1136, 636 + 48)
BAR = (80, 649, 1196, 671)  # left tip, top, right tip, bottom
GOLD = (222, 190, 134)
CREAM = (246, 228, 192)
NAVY = (12, 10, 38)
TIPS = [  # a splash for each language, in the order of native/basara3_text.inc
    ["Collect items and strengthen your character", "to face tougher challenges."],
    ["Kumpulkan item dan tingkatkan karaktermu", "untuk menghadapi tantangan yang lebih sulit."],
    ["アイテムを集めて武将を鍛え、", "さらなる強敵に挑みましょう。"],
    ["Собирайте предметы и развивайте персонажа,", "чтобы справиться с более трудными боями."],
]
SS = 2  # everything is drawn this many times larger, then brought down


def scaled(points):
    return [(x * SS, y * SS) for x, y in points]


def hexagon(box, inset=0):
    x0, y0, x1, y1 = box
    mid, half = (y0 + y1) / 2, (y1 - y0) / 2
    return scaled([(x0 + inset * 1.4, mid), (x0 + half + inset * 0.5, y0 + inset), (x1 - half - inset * 0.5, y0 + inset),
                   (x1 - inset * 1.4, mid), (x1 - half - inset * 0.5, y1 - inset), (x0 + half + inset * 0.5, y1 - inset)])


def diamond(d, x, y, r, fill=None, outline=None, width=1):
    d.polygon(scaled([(x - r, y), (x, y - r), (x + r, y), (x, y + r)]), fill=fill, outline=outline, width=width * SS)


def sakura(layer, cx, cy, r, colour=(252, 240, 238), heart=(226, 182, 110)):
    """Five notched petals round a golden middle."""
    r *= SS
    petal = Image.new("L", (int(r * 2), int(r * 2)), 0)
    d = ImageDraw.Draw(petal)
    # one petal, pointing up from the middle of the square, with its notch
    d.ellipse((r - r * 0.36, r * 0.05, r + r * 0.36, r * 0.95), fill=255)
    d.polygon([(r - r * 0.13, 0), (r, r * 0.27), (r + r * 0.13, 0)], fill=0)
    d.polygon([(r - r * 0.24, r * 0.62), (r, r * 1.02), (r + r * 0.24, r * 0.62)], fill=255)
    mask = Image.new("L", petal.size, 0)
    for i in range(5):
        mask.paste(255, (0, 0), petal.rotate(-72 * i, resample=Image.BICUBIC, center=(r, r)))
    at = (int(cx * SS - r), int(cy * SS - r))
    layer.paste(Image.new("RGBA", mask.size, colour + (255,)), at, mask)
    d = ImageDraw.Draw(layer)
    for scale, fill in ((0.24, heart), (0.11, (255, 232, 190))):
        k = r * scale
        d.ellipse((cx * SS - k, cy * SS - k, cx * SS + k, cy * SS + k), fill=fill + (255,))


def words(layer, at, text, name, size, colour, anchor="ls"):
    """Lettering with a soft dark shadow under it."""
    japanese = any(ord(ch) >= 0x2E80 for ch in text)
    f = font([CJK % ("erif", "Regular")] if japanese else SERIF_FONTS[name], size * SS)
    xy = (at[0] * SS, at[1] * SS)
    shadow = Image.new("RGBA", layer.size, (0, 0, 0, 0))
    ImageDraw.Draw(shadow).text((xy[0] + SS, xy[1] + 2 * SS), text, font=f, fill=(6, 4, 20, 230), anchor=anchor,
                                stroke_width=SS, stroke_fill=(6, 4, 20, 230))
    layer.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(2 * SS)))
    ImageDraw.Draw(layer).text(xy, text, font=f, fill=colour + (255,), anchor=anchor)


def shade():
    """The picture darkens toward the bottom, most where the tip is."""
    w, h = SCREEN
    mask = Image.new("L", SCREEN, 0)
    px = mask.load()
    for y in range(h):
        low = clamp01((y - 520) / 200.0) ** 1.3 * 175
        for x in range(w):
            near = clamp01(1.25 - ((x / 520.0) ** 2 + ((h - y) / 215.0) ** 2) ** 0.5) * 165
            px[x, y] = int(255 - (255 - low) * (255 - near) / 255)
    return mask


def loading_screen(art, tip):
    """(the picture, darkened, with an empty bar; the strip of it with the bar full)"""
    big = (SCREEN[0] * SS, SCREEN[1] * SS)
    layer = Image.new("RGBA", big, (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    x0, y0, x1, y1 = BAR
    mid = (y0 + y1) / 2
    # the tip
    sakura(layer, 62, 551, 18)
    words(layer, (88, 559), "Game Tips", "italic", 25, CREAM)
    d.line(scaled([(86, 569), (398, 569)]), fill=GOLD + (230,), width=SS)
    diamond(d, 403, 569, 4, outline=GOLD + (230,))
    for i, line in enumerate(tip):
        words(layer, (88, 592 + 21 * i), line, "plain", 16, (244, 240, 248))
    words(layer, (1232, 637), "Now Loading...", "bolditalic", 34, (255, 255, 255), anchor="rs")
    # the bar: its bed, its gold edge, the ornament at its left, the flower at its right
    d.polygon(hexagon(BAR), fill=(14, 11, 36, 218))
    d.line(hexagon(BAR) + hexagon(BAR)[:1], fill=GOLD + (255,), width=3, joint="curve")
    d.line(hexagon(BAR, 3) + hexagon(BAR, 3)[:1], fill=GOLD + (105,), width=SS // 2 or 1)
    d.line(scaled([(x0 - 30, mid), (x0, mid)]), fill=GOLD + (235,), width=SS)
    diamond(d, x0 - 17, mid, 8, fill=NAVY + (255,), outline=GOLD + (255,))
    diamond(d, x0 - 17, mid, 3, fill=CREAM + (255,))
    diamond(d, x0 - 32, mid, 3, fill=GOLD + (255,))
    empty = layer.copy()
    sakura(empty, x1 + 18, mid, 20)

    # the same, full: pink from tip to tip, pale above and deep below
    inside = Image.new("L", big, 0)
    ImageDraw.Draw(inside).polygon(hexagon(BAR, 3), fill=255)
    pink = Image.new("RGB", (1, (y1 - y0) * SS))
    stops = [(0.0, (255, 214, 248)), (0.28, (248, 150, 232)), (0.62, (222, 88, 208)), (1.0, (176, 58, 178))]
    for y in range(pink.height):
        t = y / max(pink.height - 1, 1)
        (a, ca), (b, cb) = next((p, q) for p, q in zip(stops, stops[1:]) if t <= q[0])
        k = clamp01((t - a) / (b - a))
        pink.putpixel((0, y), tuple(int(u + (v - u) * k) for u, v in zip(ca, cb)))
    paint = Image.new("RGBA", big, (0, 0, 0, 0))
    paint.paste(pink.resize((big[0], pink.height)), (0, y0 * SS))
    petals = Image.new("RGBA", big, (0, 0, 0, 0))
    for i in range(14):  # (a few petals in the pink)
        sakura(petals, 130 + i * 79 + (i * 37) % 31, mid + ((i * 53) % 11) - 5, 5 + (i * 29) % 5,
               (255, 235, 250), (255, 222, 245))
    petals.putalpha(petals.getchannel("A").point(lambda v: v * 105 // 255))
    paint.alpha_composite(petals)
    full = layer.copy()
    full.paste(paint, (0, 0), inside)
    sakura(full, x1 + 18, mid, 20)

    def over(drawn):
        img = art.convert("RGBA")
        img.alpha_composite(drawn.resize(SCREEN, Image.LANCZOS))
        return img.convert("RGB")

    return over(empty), over(full).crop(STRIP)


def atlas(size, faces=FONTS, more=""):
    """ASCII 32..126 and the characters of `more` as alpha glyphs: header, records, pixels."""
    f = font(faces, size)
    japanese = font([CJK % ("ans", "Bold")], size) if more else None
    ascent, descent = f.getmetrics()
    records, pixels = [], bytearray()
    codes = list(range(32, 127)) + sorted({ord(ch) for ch in more if ord(ch) > 126})
    for code in codes:
        ch = chr(code)
        face = japanese if code >= 0x2E80 else f
        # (from the baseline, the same for both faces)
        left, top, right, bottom = face.getbbox(ch, anchor="ls")
        w, h = max(right - left, 0), max(bottom - top, 0)
        records.append(struct.pack("<hhhhHHII", w, h, left, top + ascent, int(round(face.getlength(ch))), 0,
                                   len(pixels), code))
        if w and h:
            g = Image.new("L", (w, h), 0)
            ImageDraw.Draw(g).text((-left, -top), ch, font=face, fill=255, anchor="ls")
            pixels += g.tobytes()
    return struct.pack("<HHHH", ascent + descent, ascent, len(codes), 0) + b"".join(records) + bytes(pixels)


def nro_version(repo):
    text = open(os.path.join(repo, "switch/basara3-nx/nro.ini"), encoding="utf-8").read()
    m = re.search(r"^version\s*=\s*(\S+)", text, re.M)
    return m.group(1) if m else "0.0.0"


def main():
    repo, game = sys.argv[1], sys.argv[2]
    out = os.path.join(game, "assets")
    os.makedirs(out, exist_ok=True)
    version = nro_version(repo)
    menu_src, music_src, cover_src, splash_src = (
        os.path.join(repo, n) for n in ("main-menu.webp", "main-menu.mp3", "cover-art.webp", "splashscreen.jpg"))
    # nothing it is made from changed: nothing to do (the pictures take a minute)
    seed = os.path.join(repo, "testing_logs", "seed-shaders.pack")
    target = os.path.join(game, "native", "basara3_assets.cpp")
    icon = os.path.join(repo, "switch/basara3-nx/icon.jpg")
    made = hashlib.sha256(version.encode())
    for path in (__file__, os.path.join(repo, "switch/basara3-nx/native/basara3_text.inc"), menu_src, music_src,
                 cover_src, splash_src, seed):
        made.update(open(path, "rb").read() if os.path.exists(path) else b"-")
        made.update(b"|")
    stamp = os.path.join(out, "made-from")
    if (os.path.exists(stamp) and open(stamp).read() == made.hexdigest() and os.path.exists(target)
            and (os.path.exists(icon) or not os.path.exists(cover_src))):
        print("   aset: tidak berubah")
        return
    if os.path.exists(stamp):
        os.remove(stamp)
    blobs = {}

    def jpeg(name, img):
        path = os.path.join(out, name)
        img.save(path, "JPEG", quality=92, optimize=False, progressive=False, subsampling=0)
        return path

    if os.path.exists(menu_src):
        art = Image.open(menu_src).convert("RGB")
        if art.size != ART:
            art = art.resize(ART, Image.LANCZOS)
        version_line(art, version)
        for selected in range(4):
            img = art.copy()
            if selected != 0:
                brush_to_grey(img, *BUTTONS[0])
                brush_to_red(img, *BUTTONS[selected])
            blobs["menu%d" % selected] = jpeg("menu%d.jpg" % selected, img.resize(SCREEN, Image.LANCZOS))
    if os.path.exists(music_src):
        path = os.path.join(out, "music.mp3")
        shutil.copyfile(music_src, path)
        blobs["music"] = path
    if os.path.exists(splash_src) or os.path.exists(cover_src):
        # the splash: splashscreen.jpg (the cover without one), cut to 16:9. A
        # taller picture keeps more of its top - the head; the bar covers the feet.
        own = os.path.exists(splash_src)
        art = Image.open(splash_src if own else cover_src).convert("RGB")
        w, h = art.size
        cw, ch = (w, w * 9 // 16) if w * 9 <= h * 16 else (h * 16 // 9, h)
        x, y = (w - cw) // 2, (h - ch) * (1 if own else 2) // 4
        art = art.crop((x, y, x + cw, y + ch)).resize(SCREEN, Image.LANCZOS)
        art.paste(Image.new("RGB", SCREEN, NAVY), (0, 0), shade())
        with multiprocessing.Pool(len(TIPS)) as pool:
            drawn = pool.starmap(loading_screen, [(art, tip) for tip in TIPS])
        for i, (screen, full) in enumerate(drawn):
            blobs["splash%d" % i] = jpeg("splash%d.jpg" % i, screen)
        blobs["splashfill"] = jpeg("splashfill.jpg", full)
    if os.path.exists(cover_src):
        cover = Image.open(cover_src).convert("RGB")
        w, h = cover.size
        side = min(w, h)
        icon = cover.crop(((w - side) // 2, (h - side) // 2, (w + side) // 2, (h + side) // 2))
        icon.resize((256, 256), Image.LANCZOS).save(
            os.path.join(repo, "switch/basara3-nx/icon.jpg"), "JPEG", quality=92, progressive=False)
    texts = open(os.path.join(repo, "switch/basara3-nx/native/basara3_text.inc"), encoding="utf-8").read()
    for name, size, faces, more in (("font_small", 24, FONTS, texts), ("font_big", 36, FONTS, texts),
                                    ("font_splash", 19, SERIF_FONTS["bold"], "")):
        path = os.path.join(out, name + ".bin")
        open(path, "wb").write(atlas(size, faces, more))
        blobs[name] = path

    # shaders compiled in earlier runs (tools/merge-shader-packs.py), when there
    if os.path.exists(seed):
        path = os.path.join(out, "seed.pack")
        shutil.copyfile(seed, path)
        blobs["seed"] = path

    # The table. The digest of each file is written into the source, so a changed
    # picture is compiled in again.
    lines = ["// Generated by tools/make-assets.py; not in the repository.", "#include <cstddef>", ""]
    names = ["menu0", "menu1", "menu2", "menu3", "splash0", "splash1", "splash2", "splash3", "splashfill", "music", "font_small", "font_big",
             "font_splash", "seed"]
    for name in names:
        path = blobs.get(name)
        if path:
            data = open(path, "rb").read()
            lines.append("// %s %s" % (name, hashlib.sha256(data).hexdigest()))
            lines.append('__asm__(".section .rodata\\n.balign 16\\n.global b3_%s\\nb3_%s:\\n.incbin \\"%s\\"\\n'
                         '.global b3_%s_end\\nb3_%s_end:\\n.byte 0\\n.previous\\n");'
                         % (name, name, os.path.abspath(path), name, name))
        else:
            lines.append('__asm__(".section .rodata\\n.global b3_%s\\n.global b3_%s_end\\nb3_%s:\\nb3_%s_end:\\n'
                         '.byte 0\\n.previous\\n");' % (name, name, name, name))
    lines.append('extern "C" const char b3_version[] = "%s";' % version)
    text = "\n".join(lines) + "\n"
    if not os.path.exists(target) or open(target).read() != text:
        open(target, "w").write(text)
        print("   diperbarui: native/basara3_assets.cpp")
    open(stamp, "w").write(made.hexdigest())
    print("   aset: versi %s, %s" % (version, ", ".join(n for n in names if n in blobs)))


if __name__ == "__main__":
    main()
