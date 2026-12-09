#!/usr/bin/env python3
"""README and release images from the showcase renders.

usage: mkpromo.py <clean renders> <glass renders> [out dir, default docs/screenshots] [<clean 1.8 renders> <glass 1.8 renders>]
where each renders folder is the output of `build/host <root> showcase` (with test/mkshowcase.py
data; GLASS=1 for the Glass style), and the 1.8 ones of `build/host <root> showcase18` (with
test/mkshowcase18.py data and its fake network). Writes:
  hero-both-screens.png         both Thor screens in a device frame (Glass): a system's box art on top, the Library below
  hero-clean-both-screens.png   the same in the Clean style
  looks-clean-vs-glass.png      the two styles side by side
  01-06 (the main screens), 07-10 (sort preview, undo, Look settings) and
  11-18 (the Library, box art, folder sizes, Delete, deleted files on Activity, Game art settings, internal storage)
"""
import os, sys
from PIL import Image, ImageDraw, ImageFont

clean, glass = sys.argv[1], sys.argv[2]
out = sys.argv[3] if len(sys.argv) > 3 else "docs/screenshots"
clean18, glass18 = (sys.argv[4], sys.argv[5]) if len(sys.argv) > 5 else (None, None)
os.makedirs(out, exist_ok=True)
FONT = "/usr/share/fonts/opentype/inter/Inter-SemiBold.otf"
FONT_R = "/usr/share/fonts/opentype/inter/Inter-Regular.otf"


def load(d, n):
    return Image.open(os.path.join(d, n)).convert("RGB")


def rounded(im, r):
    m = Image.new("L", im.size, 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, im.size[0] - 1, im.size[1] - 1], r, fill=255)
    return m


def shot(src, name, dest, h=720):
    im = load(src, name)
    w = round(im.size[0] * h / im.size[1])
    im.resize((w, h), Image.LANCZOS).save(os.path.join(out, dest), optimize=True)


# ---- the screenshots (720 px tall)
for src, n, d in [(glass, "show_top_sort.ppm", "01-sort-unpacking.png"), (glass, "show_bottom_library.ppm", "02-library-bottom-screen.png"),
                  (clean, "show_top_activity.ppm", "03-activity.png"), (glass, "show_bottom_unpack.ppm", "04-unpack-dialog.png"),
                  (clean, "show_bottom_screens.ppm", "05-screens-menu.png"), (clean, "show_top_settings.ppm", "06-settings.png"),
                  (glass, "show_top_preview.ppm", "07-sort-preview.png"), (glass, "show_bottom_undo.ppm", "08-undo.png"),
                  (clean, "show_top_activity_undo.ppm", "09-activity-undo.png"), (glass, "show_top_settings_look.ppm", "10-style-setting.png")]:
    shot(src, n, d)
if clean18:
    for src, n, d in [(glass18, "show_top_library_home.ppm", "11-library.png"), (glass18, "show_top_system_gba.ppm", "12-box-art.png"),
                      (clean18, "show_top_storage_roms.ppm", "13-folder-sizes.png"), (glass18, "show_top_storage_delete.ppm", "14-delete.png"),
                      (clean18, "show_bottom_activity_deleted.ppm", "15-activity-deleted.png"), (clean18, "show_bottom_system_snes.ppm", "16-box-art-bottom-screen.png"),
                      (clean18, "show_top_settings_art.ppm", "17-game-art-setting.png"), (clean18, "show_bottom_storage_internal.ppm", "18-internal-storage.png")]:
        shot(src, n, d)


# ---- hero: top screen above bottom screen, each in a dark bezel (the Thor's clamshell)
def hero(src, dest, top_name="show_top_sort.ppm", bot_name="show_bottom_library.ppm"):
    W, H = 1400, 1585
    bg = Image.new("RGB", (W, H), (13, 14, 19))
    d = ImageDraw.Draw(bg)
    k = 1244 / 1920
    top = load(src, top_name).resize((1244, round(1080 * k)), Image.LANCZOS)
    bot = load(src, bot_name).resize((round(1240 * k), round(1080 * k)), Image.LANCZOS)

    def device(x, y, scr, pad=16, r=40):
        w, h = scr.size
        d.rounded_rectangle([x - pad, y - pad, x + w + pad, y + h + pad], r, fill=(22, 23, 29), outline=(52, 54, 62), width=2)
        bg.paste(scr, (x, y), rounded(scr, 14))
    tx, ty = (W - top.size[0]) // 2, 55
    device(tx, ty, top)
    hy = ty + top.size[1] + 16 + 6
    d.rounded_rectangle([350, hy, 1050, hy + 36], 12, fill=(20, 21, 27))
    bx, by = (W - bot.size[0]) // 2, hy + 36 + 22
    device(bx, by, bot)
    bg.save(os.path.join(out, dest), optimize=True)


if clean18:
    hero(glass18, "hero-both-screens.png", "show_top_system_gba.ppm", "show_bottom_library_home.ppm")
    hero(clean18, "hero-clean-both-screens.png", "show_top_system_gba.ppm", "show_bottom_library_home.ppm")
else:
    hero(glass, "hero-both-screens.png")
    hero(clean, "hero-clean-both-screens.png")

# ---- the two styles side by side
W1, H1 = 1100, 619
im = Image.new("RGB", (W1 * 2 + 90, H1 + 150), (13, 14, 19))
d = ImageDraw.Draw(im)
f1, f2 = ImageFont.truetype(FONT, 40), ImageFont.truetype(FONT_R, 26)
for i, (src, title, sub) in enumerate([(clean, "Clean", "Flat cards, like ROM Tools for PC"), (glass, "Glass", "Frosted glass over a soft colour field")]):
    x = 30 + i * (W1 + 30)
    d.text((x + 4, 28), title, font=f1, fill=(243, 243, 245))
    d.text((x + 4 + d.textlength(title, font=f1) + 18, 42), sub, font=f2, fill=(160, 162, 172))
    scr = load(src, "show_top_sort.ppm").resize((W1, H1), Image.LANCZOS)
    im.paste(scr, (x, 110), rounded(scr, 18))
im.save(os.path.join(out, "looks-clean-vs-glass.png"), optimize=True)
print("ok:", len(os.listdir(out)), "images in", out)
