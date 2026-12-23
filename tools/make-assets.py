#!/usr/bin/env python3
"""Start menu, splash, font and icon of the port, from the pictures in the repo root.

    python3 tools/make-assets.py <repo> <game build dir>

Reads main-menu.webp, main-menu.mp3 and cover-art.webp (Capcom's art: never
committed). Writes into <game>/assets/ the pictures the natives draw, into
<game>/native/basara3_assets.cpp the table that links them into the NRO, and
<repo>/switch/basara3-nx/icon.jpg. Without the pictures it writes an empty
table: the game then starts straight away, as before.

Needs python3-pil (apt), fonts-dejavu-core.
"""
import hashlib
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
FONTS = [
    "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
]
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
    inside = wide.crop((24, 24, 24 + red.width, 24 + red.height)).load()
    tx0, ty0, tx1, ty1 = textbox
    paper = paper_colour(img, box)
    for y in range(y0, y1):
        for x in range(x0, x1):
            r, g, b = px[x, y]
            redness = clamp01((r - max(g, b) - 8) / 60.0)
            lum = (r * 3 + g * 6 + b) / 10.0
            letter = inside[x - x0, y - y0] and tx0 <= x < tx1 and ty0 <= y < ty1
            if letter and redness < 1.0 and lum > 90:
                k = clamp01((lum - 90) / 90.0) * (1.0 - redness)
            else:
                k = 0.0
            if redness <= 0 and k <= 0:
                continue
            grey = 142 + min(lum, 110) * 0.5
            if x < tx0 + 105 and letter:  # the diamond: an icon, so dark
                grey = 45 + lum * 0.4
            out = []
            for i, c in enumerate((r, g, b)):
                v = c * (1 - redness) + (grey * 0.85 + paper[i] * 0.15) * redness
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


def atlas(size):
    """ASCII 32..126 as alpha glyphs: header, 95 records, pixels."""
    f = font(FONTS, size)
    ascent, descent = f.getmetrics()
    records, pixels = [], bytearray()
    for code in range(32, 127):
        ch = chr(code)
        left, top, right, bottom = f.getbbox(ch)
        w, h = max(right - left, 0), max(bottom - top, 0)
        records.append(struct.pack("<hhhhHHI", w, h, left, top, int(round(f.getlength(ch))), 0, len(pixels)))
        if w and h:
            g = Image.new("L", (w, h), 0)
            ImageDraw.Draw(g).text((-left, -top), ch, font=f, fill=255)
            pixels += g.tobytes()
    return struct.pack("<HH", ascent + descent, ascent) + b"".join(records) + bytes(pixels)


def nro_version(repo):
    text = open(os.path.join(repo, "switch/basara3-nx/nro.ini"), encoding="utf-8").read()
    m = re.search(r"^version\s*=\s*(\S+)", text, re.M)
    return m.group(1) if m else "0.0.0"


def main():
    repo, game = sys.argv[1], sys.argv[2]
    out = os.path.join(game, "assets")
    os.makedirs(out, exist_ok=True)
    version = nro_version(repo)
    menu_src, music_src, cover_src = (os.path.join(repo, n) for n in ("main-menu.webp", "main-menu.mp3", "cover-art.webp"))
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
    if os.path.exists(cover_src):
        cover = Image.open(cover_src).convert("RGB")
        w, h = cover.size
        # the splash: the whole picture, cut to 16:9 around its middle
        cw, ch = (w, w * 9 // 16) if w * 9 <= h * 16 else (h * 16 // 9, h)
        splash = cover.crop(((w - cw) // 2, (h - ch) // 2, (w - cw) // 2 + cw, (h - ch) // 2 + ch))
        blobs["splash"] = jpeg("splash.jpg", splash.resize(SCREEN, Image.LANCZOS))
        side = min(w, h)
        icon = cover.crop(((w - side) // 2, (h - side) // 2, (w + side) // 2, (h + side) // 2))
        icon.resize((256, 256), Image.LANCZOS).save(
            os.path.join(repo, "switch/basara3-nx/icon.jpg"), "JPEG", quality=92, progressive=False)
    for name, size in (("font_small", 24), ("font_big", 36)):
        path = os.path.join(out, name + ".bin")
        open(path, "wb").write(atlas(size))
        blobs[name] = path

    # The table. The digest of each file is written into the source, so a changed
    # picture is compiled in again.
    lines = ["// Generated by tools/make-assets.py; not in the repository.", "#include <cstddef>", ""]
    names = ["menu0", "menu1", "menu2", "menu3", "splash", "music", "font_small", "font_big"]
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
    target = os.path.join(game, "native", "basara3_assets.cpp")
    if not os.path.exists(target) or open(target).read() != text:
        open(target, "w").write(text)
        print("   diperbarui: native/basara3_assets.cpp")
    print("   aset: versi %s, %s" % (version, ", ".join(n for n in names if n in blobs)))


if __name__ == "__main__":
    main()
