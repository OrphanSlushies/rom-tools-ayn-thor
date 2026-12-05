#!/usr/bin/env python3
"""Draws the ROM Tools icon: the Thor's two screens stacked, with a download arrow on the top screen.

Writes an adaptive icon (Android 8+): a 432x432 background (blue gradient) and a 432x432 foreground
(screens + arrow) kept inside the 66 dp safe zone, plus a flat 512 px preview.
usage: mkicon.py <outdir>
"""
import sys, os
from PIL import Image, ImageDraw, ImageFilter

SS = 4                     # supersampling for smooth edges
N = 432                    # 108 dp at xxxhdpi
TOP, BOTTOM = (124, 200, 255), (24, 104, 222)
ARROW = (30, 96, 214)


def background(n):
    im = Image.new("RGB", (n, n))
    d = ImageDraw.Draw(im)
    for y in range(n):
        t = y / (n - 1)
        d.line([(0, y), (n, y)], fill=tuple(int(a + (b - a) * t) for a, b in zip(TOP, BOTTOM)))
    # soft highlight in the upper left, like the Glass theme
    glow = Image.new("L", (n, n), 0)
    ImageDraw.Draw(glow).ellipse((-n * 0.25, -n * 0.45, n * 0.85, n * 0.45), fill=70)
    glow = glow.filter(ImageFilter.GaussianBlur(n * 0.08))
    return Image.composite(Image.new("RGB", (n, n), (255, 255, 255)), im, glow)


def foreground(n):
    s = n * SS
    im = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    c = s / 2
    k = s / 432 * 0.8         # keeps everything inside the 66 dp circle every launcher shape shows
    # screen sizes keep the Thor's shapes: top 16:9, bottom 31:27
    tw, th = 196 * k, 196 * 9 / 16 * k
    bw, bh = 128 * k, 128 * 27 / 31 * k
    gap = 16 * k
    total = th + gap + bh
    ty = c - total / 2
    by = ty + th + gap
    r = 16 * k
    # shadow under both screens
    sh = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    sd = ImageDraw.Draw(sh)
    sd.rounded_rectangle((c - tw / 2, ty + 6 * k, c + tw / 2, ty + th + 6 * k), r, fill=(10, 40, 110, 90))
    sd.rounded_rectangle((c - bw / 2, by + 6 * k, c + bw / 2, by + bh + 6 * k), r, fill=(10, 40, 110, 90))
    sh = sh.filter(ImageFilter.GaussianBlur(8 * k))
    im.alpha_composite(sh)
    d = ImageDraw.Draw(im)
    # bottom screen: frosted white, top screen: solid white with the arrow
    d.rounded_rectangle((c - bw / 2, by, c + bw / 2, by + bh), r, fill=(255, 255, 255, 150))
    d.rounded_rectangle((c - tw / 2, ty, c + tw / 2, ty + th), r, fill=(255, 255, 255, 255))
    # download arrow centred on the top screen
    cy = ty + th / 2
    sw = 15 * k               # shaft width
    hw, hh = 32 * k, 26 * k   # head half-width and height
    top_y = cy - 44 * k
    tip_y = cy + 22 * k
    d.rectangle((c - sw / 2, top_y, c + sw / 2, tip_y - hh + 2 * k), fill=ARROW)
    d.polygon([(c - hw, tip_y - hh), (c + hw, tip_y - hh), (c, tip_y)], fill=ARROW)
    d.rounded_rectangle((c - 42 * k, cy + 32 * k, c + 42 * k, cy + 44 * k), 3 * k, fill=ARROW)
    return im.resize((n, n), Image.LANCZOS)


def masked(bg, fg, size, shape):
    """what a launcher shows: the 72 dp middle of the 108 dp layers, cut to a shape"""
    full = bg.convert("RGBA")
    full.alpha_composite(fg)
    inset = int(full.width * 18 / 108)
    view = full.crop((inset, inset, full.width - inset, full.height - inset)).resize((size, size), Image.LANCZOS)
    m = Image.new("L", (size * SS, size * SS), 0)
    md = ImageDraw.Draw(m)
    if shape == "circle":
        md.ellipse((0, 0, size * SS - 1, size * SS - 1), fill=255)
    else:
        md.rounded_rectangle((0, 0, size * SS - 1, size * SS - 1), size * SS * (0.22 if shape == "rounded" else 0.32), fill=255)
    m = m.resize((size, size), Image.LANCZOS)
    out = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    out.paste(view, (0, 0), m)
    return out


def main(outdir):
    os.makedirs(outdir, exist_ok=True)
    bg, fg = background(N), foreground(N)
    bg.save(os.path.join(outdir, "icon_bg.png"), optimize=True)
    fg.save(os.path.join(outdir, "icon_fg.png"), optimize=True)
    masked(bg, fg, 512, "rounded").save(os.path.join(outdir, "icon_preview.png"), optimize=True)
    # how it looks under different launcher shapes, on a dark home screen
    sheet = Image.new("RGBA", (3 * 300 + 80, 380), (14, 16, 22, 255))
    for i, shape in enumerate(("rounded", "squircle", "circle")):
        sheet.alpha_composite(masked(bg, fg, 240, shape), (40 + i * 300 + 30, 50))
    sheet.save(os.path.join(outdir, "icon_shapes.png"), optimize=True)


if __name__ == "__main__":
    main(sys.argv[1])
