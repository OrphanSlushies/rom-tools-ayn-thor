"""README images from the showcase renders (build/host <root> showcase):
hero-both-screens.png (both screens in a Thor-style frame) and the 01-06 screenshots."""
import sys, os
from PIL import Image, ImageDraw
src = sys.argv[1] if len(sys.argv) > 1 else "."
out = sys.argv[2] if len(sys.argv) > 2 else "docs/screenshots"
os.makedirs(out, exist_ok=True)
def load(n): return Image.open(os.path.join(src, n)).convert("RGB")
def rounded(im, r):
    m = Image.new("L", im.size, 0); ImageDraw.Draw(m).rounded_rectangle([0, 0, im.size[0] - 1, im.size[1] - 1], r, fill=255); return m
# screenshots at 720 px tall
shots = [("show_top_sort.ppm", "01-sort-unpacking.png"), ("show_bottom_library.ppm", "02-library-bottom-screen.png"),
         ("show_top_activity.ppm", "03-activity.png"), ("show_bottom_unpack.ppm", "04-unpack-dialog.png"),
         ("show_bottom_screens.ppm", "05-screens-menu.png"), ("show_top_settings.ppm", "06-settings.png")]
for s, d in shots:
    im = load(s); w = round(im.size[0] * 720 / im.size[1]); im.resize((w, 720), Image.LANCZOS).save(os.path.join(out, d), optimize=True)
# hero: top screen above bottom screen, each in a dark bezel
W, H = 1400, 1585
bg = Image.new("RGB", (W, H), (13, 14, 19)); d = ImageDraw.Draw(bg)
k = 1244 / 1920
top = load("show_top_sort.ppm").resize((1244, round(1080 * k)), Image.LANCZOS)
bot = load("show_bottom_library.ppm").resize((round(1240 * k), round(1080 * k)), Image.LANCZOS)
def device(x, y, scr, pad=16, r=40):
    w, h = scr.size
    d.rounded_rectangle([x - pad, y - pad, x + w + pad, y + h + pad], r, fill=(22, 23, 29), outline=(52, 54, 62), width=2)
    bg.paste(scr, (x, y), rounded(scr, 14))
tx, ty = (W - top.size[0]) // 2, 55
device(tx, ty, top)
hy = ty + top.size[1] + 16 + 6
d.rounded_rectangle([350, hy, 1050, hy + 36], 12, fill=(20, 21, 27))   # hinge
bx, by = (W - bot.size[0]) // 2, hy + 36 + 22
device(bx, by, bot)
bg.save(os.path.join(out, "hero-both-screens.png"), optimize=True)
print("ok")
