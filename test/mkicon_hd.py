"""HD exports of the app icon: 2048 px layers, 1024 px launcher previews, a shapes sheet. usage: mkicon_hd.py <outdir>"""
import sys, os
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import mkicon
from PIL import Image
out = sys.argv[1]; os.makedirs(out, exist_ok=True)
bg, fg = mkicon.background(2048), mkicon.foreground(2048)
bg.save(os.path.join(out, "icon-background-2048.png"), optimize=True)
fg.save(os.path.join(out, "icon-foreground-2048.png"), optimize=True)
for shape in ("rounded", "squircle", "circle"):
    mkicon.masked(bg, fg, 1024, shape).save(os.path.join(out, "icon-%s-1024.png" % shape), optimize=True)
sheet = Image.new("RGBA", (3 * 900 + 240, 1140), (14, 16, 22, 255))
for i, shape in enumerate(("rounded", "squircle", "circle")):
    sheet.alpha_composite(mkicon.masked(bg, fg, 720, shape), (120 + i * 900 + 90, 150))
sheet.save(os.path.join(out, "icon-shapes-sheet.png"), optimize=True)
print("ok")
