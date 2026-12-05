"""GitHub social preview (1280x640): title on the left, both screens on the right."""
import sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter
src, out = sys.argv[1], sys.argv[2]
F = "/usr/share/fonts/opentype/inter/Inter-"
W, H = 1280, 640
bg = Image.new("RGB", (W, H), (13, 14, 19))
# soft colour glows like the app background
glow = Image.new("RGB", (W, H), (0, 0, 0)); g = ImageDraw.Draw(glow)
g.ellipse([-200, -260, 520, 380], fill=(110, 30, 60)); g.ellipse([820, -240, 1500, 360], fill=(30, 60, 140)); g.ellipse([300, 380, 1100, 900], fill=(20, 80, 60))
bg = Image.blend(bg, glow.filter(ImageFilter.GaussianBlur(140)), 0.55)
d = ImageDraw.Draw(bg)
def rounded(im, r):
    m = Image.new("L", im.size, 0); ImageDraw.Draw(m).rounded_rectangle([0, 0, im.size[0] - 1, im.size[1] - 1], r, fill=255); return m
def device(scr, x, y, pad=10, r=26):
    w, h = scr.size
    d.rounded_rectangle([x - pad, y - pad, x + w + pad, y + h + pad], r, fill=(22, 23, 29), outline=(58, 60, 70), width=2)
    bg.paste(scr, (x, y), rounded(scr, 10))
top = Image.open(src + "/show_top_sort.ppm").convert("RGB").resize((640, 360), Image.LANCZOS)
bot = Image.open(src + "/show_bottom_library.ppm").convert("RGB").resize((413, 360), Image.LANCZOS)
device(top, 600, 52)
d.rounded_rectangle([720, 432, 1120, 450], 8, fill=(20, 21, 27))
device(bot, 714, 470 - 2 + 0, pad=10)
# crop bottom screen to fit: paste again clipped by canvas (bottom device overflows, which reads as "continues below")
t1 = ImageFont.truetype(F + "Bold.otf", 74); t2 = ImageFont.truetype(F + "Regular.otf", 30); t3 = ImageFont.truetype(F + "SemiBold.otf", 24)
d.text((64, 170), "ROM Tools", font=t1, fill=(245, 246, 250))
d.text((68, 262), "for the AYN Thor", font=t2, fill=(170, 175, 190))
lines = ["Sorts ROM downloads into ES-DE folders", "Unpacks .7z and .rar on the device", "Top screen, bottom screen, or both"]
y = 340
for ln in lines:
    d.ellipse([70, y + 11, 82, y + 23], fill=(64, 156, 255))
    d.text((96, y), ln, font=t3, fill=(220, 223, 232)); y += 46
bg.save(out, optimize=True)
print("ok")
