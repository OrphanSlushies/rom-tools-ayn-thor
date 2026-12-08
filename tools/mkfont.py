#!/usr/bin/env python3
"""Bakes Inter (SIL Open Font License) into anti-aliased glyph atlases as a C source file.

The app draws text itself (there is no text API in the Android NDK), so glyphs are rendered
here at a few pixel sizes and the app picks the closest size for the screen it is on.
usage: mkfont.py <out.c>
"""
import sys, os
from PIL import Image, ImageDraw, ImageFont
from fontTools.ttLib import TTFont

FONTS = {
    "reg": "/usr/share/fonts/opentype/inter/Inter-Regular.otf",
    "semi": "/usr/share/fonts/opentype/inter/Inter-SemiBold.otf",
}
SIZES = {
    # Clean UI Kit touch sizes at 2 px per dp: tiny 24, small 26, body 30, section 34, title 56
    "reg": [16, 19, 22, 24, 25, 26, 28, 30, 34, 38],
    "semi": [16, 19, 22, 24, 25, 26, 28, 30, 31, 34, 38, 46, 54, 56, 64],
}
EXTRA = [0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2026, 0x2190, 0x2191,
         0x2192, 0x2193, 0x2713, 0x2715, 0x00D7, 0x2212, 0x25B2, 0x25BC, 0x25CF, 0x2605,
         0x2122, 0x2120, 0x2032, 0x2033, 0x201E, 0x2039, 0x203A, 0x2116, 0x20AC]
# game names: Latin Extended-A (Pokémon is already in Latin-1; this adds ł, ő, œ, š, ž and friends)
EXTRA += list(range(0x100, 0x180))
CHARS = sorted(set(list(range(32, 127)) + list(range(160, 256)) + EXTRA))   # sorted: the app looks glyphs up by binary search


assert CHARS == sorted(CHARS), "the app finds glyphs by binary search"


def bake(key, size, cmap):
    font = ImageFont.truetype(FONTS[key], size)
    asc, desc = font.getmetrics()
    glyphs, blob = [], bytearray()
    for cp in CHARS:
        if cp not in cmap:
            continue
        ch = chr(cp)
        adv = int(round(font.getlength(ch) * 64))
        x0, y0, x1, y1 = font.getbbox(ch, anchor="ls")
        w, h = max(0, x1 - x0), max(0, y1 - y0)
        off = len(blob)
        if w and h:
            im = Image.new("L", (w, h), 0)
            ImageDraw.Draw(im).text((-x0, -y0), ch, font=font, fill=255, anchor="ls")
            blob += im.tobytes()
        glyphs.append((cp, adv, x0, y0, w, h, off))
    return asc, desc, glyphs, blob


def main(out):
    # FONT_SCALE=2: also bake double sizes (desktop HD renders only; the app keeps the normal set)
    k = int(os.environ.get("FONT_SCALE", "1"))
    if k > 1:
        for key in SIZES:
            SIZES[key] = sorted(set(SIZES[key] + [v * k for v in SIZES[key]]))
    lines = ['#include "font.h"', ""]
    table = []
    for key in ("reg", "semi"):
        cmap = TTFont(FONTS[key]).getBestCmap()
        for size in SIZES[key]:
            asc, desc, glyphs, blob = bake(key, size, cmap)
            name = "%s%d" % (key, size)
            lines.append("static const unsigned char %s_px[%d] = {" % (name, max(1, len(blob))))
            for i in range(0, len(blob), 40):
                lines.append(",".join(str(b) for b in blob[i:i + 40]) + ",")
            if not blob:
                lines.append("0")
            lines.append("};")
            lines.append("static const Glyph %s_g[%d] = {" % (name, len(glyphs)))
            for g in glyphs:
                lines.append("{%d,%d,%d,%d,%d,%d,%d}," % g)
            lines.append("};")
            table.append("{%d,%d,%d,%d,%d,%s_g,%s_px}" % (
                size, 1 if key == "semi" else 0, asc, desc, len(glyphs), name, name))
    lines.append("const Font g_fonts[%d] = {" % len(table))
    lines += [t + "," for t in table]
    lines.append("};")
    lines.append("const int g_font_count = %d;" % len(table))
    open(out, "w").write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main(sys.argv[1])
