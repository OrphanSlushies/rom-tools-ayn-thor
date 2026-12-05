"""HD promotional images from the 2x renders (HD_SCALE=2 build/host_hd <root> showcase).
usage: mkpromo_hd.py <dir with show_*.ppm> <outdir>"""
import sys, os
from PIL import Image, ImageDraw, ImageFont, ImageFilter
src, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
K = 2   # everything below is the 1x layout times K
F = "/usr/share/fonts/opentype/inter/Inter-"
def load(n): return Image.open(os.path.join(src, n)).convert("RGB")
def rounded(im, r):
    m = Image.new("L", im.size, 0); ImageDraw.Draw(m).rounded_rectangle([0, 0, im.size[0] - 1, im.size[1] - 1], r, fill=255); return m

# 1. framed hero: top screen above bottom screen
W, H = 1400 * K, 1585 * K
bg = Image.new("RGB", (W, H), (13, 14, 19)); d = ImageDraw.Draw(bg)
tw = 1244 * K
top = load("show_top_sort.ppm").resize((tw, round(tw * 1080 / 1920)), Image.LANCZOS)
bot = load("show_bottom_library.ppm").resize((round(tw * 1240 / 1920), round(tw * 1080 / 1920)), Image.LANCZOS)
def device(img, draw, x, y, scr, pad, r, rs):
    w, h = scr.size
    draw.rounded_rectangle([x - pad, y - pad, x + w + pad, y + h + pad], r, fill=(22, 23, 29), outline=(52, 54, 62), width=2 * K)
    img.paste(scr, (x, y), rounded(scr, rs))
tx, ty = (W - top.size[0]) // 2, 55 * K
device(bg, d, tx, ty, top, 16 * K, 40 * K, 14 * K)
hy = ty + top.size[1] + 22 * K
d.rounded_rectangle([350 * K, hy, 1050 * K, hy + 36 * K], 12 * K, fill=(20, 21, 27))
device(bg, d, (W - bot.size[0]) // 2, hy + 58 * K, bot, 16 * K, 40 * K, 14 * K)
bg.save(os.path.join(out, "hero-both-screens-HD.png"), optimize=True)

# 2. both screens at full size, stacked as on the Thor (no frame)
t, b = load("show_top_sort.ppm"), load("show_bottom_library.ppm")
gap = 60
st = Image.new("RGB", (t.width, t.height + gap + b.height), (0, 0, 0))
st.paste(t, (0, 0)); st.paste(b, ((t.width - b.width) // 2, t.height + gap))
st.save(os.path.join(out, "both-screens-full-size-4K.png"), optimize=True)

# 3. social preview 2560x1280
W, H = 1280 * K, 640 * K
sp = Image.new("RGB", (W, H), (13, 14, 19))
glow = Image.new("RGB", (W, H)); g = ImageDraw.Draw(glow)
g.ellipse([-200 * K, -260 * K, 520 * K, 380 * K], fill=(110, 30, 60)); g.ellipse([820 * K, -240 * K, 1500 * K, 360 * K], fill=(30, 60, 140)); g.ellipse([300 * K, 380 * K, 1100 * K, 900 * K], fill=(20, 80, 60))
sp = Image.blend(sp, glow.filter(ImageFilter.GaussianBlur(140 * K)), 0.55)
d = ImageDraw.Draw(sp)
t2 = load("show_top_sort.ppm").resize((640 * K, 360 * K), Image.LANCZOS)
b2 = load("show_bottom_library.ppm").resize((413 * K, 360 * K), Image.LANCZOS)
device(sp, d, 600 * K, 52 * K, t2, 10 * K, 26 * K, 10 * K)
d.rounded_rectangle([720 * K, 432 * K, 1120 * K, 450 * K], 8 * K, fill=(20, 21, 27))
device(sp, d, 714 * K, 468 * K, b2, 10 * K, 26 * K, 10 * K)
f1 = ImageFont.truetype(F + "Bold.otf", 74 * K); f2 = ImageFont.truetype(F + "Regular.otf", 30 * K); f3 = ImageFont.truetype(F + "SemiBold.otf", 24 * K)
d.text((64 * K, 170 * K), "ROM Tools", font=f1, fill=(245, 246, 250))
d.text((68 * K, 262 * K), "for the AYN Thor", font=f2, fill=(170, 175, 190))
y = 340 * K
for ln in ["Sorts ROM downloads into ES-DE folders", "Unpacks .7z and .rar on the device", "Top screen, bottom screen, or both"]:
    d.ellipse([70 * K, y + 11 * K, 82 * K, y + 23 * K], fill=(64, 156, 255))
    d.text((96 * K, y), ln, font=f3, fill=(220, 223, 232)); y += 46 * K
sp.save(os.path.join(out, "social-preview-HD.png"), optimize=True)
print("ok")
