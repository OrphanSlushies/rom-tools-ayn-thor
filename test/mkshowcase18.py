#!/usr/bin/env python3
"""A Thor-like storage tree and box art for the 1.8 README screenshots (Storage page, box art, Delete).

usage: mkshowcase18.py <root> <fake network dir>
Files are sparse (real-looking sizes, no disk use). The box art is drawn here (sample covers with each
game's title): the real covers come from the LaunchBox Games Database on the device.
"""
import os, sys, shutil, zipfile, random, colorsys
from PIL import Image, ImageDraw, ImageFont

R, NET = sys.argv[1], sys.argv[2]
MB, GB = 1 << 20, 1 << 30
shutil.rmtree(R, ignore_errors=True)
INT = os.path.join(R, "storage", "emulated", "0")
SD = os.path.join(R, "storage", "1234-ABCD")
random.seed(18)


def sparse(path, size):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.truncate(size)


GAMES = {
    "gba": [("Advance Wars (USA)", "Advance Wars", 8), ("Castlevania - Aria of Sorrow (USA)", "Castlevania: Aria of Sorrow", 8),
            ("Golden Sun (USA, Europe)", "Golden Sun", 8), ("Kirby & The Amazing Mirror (USA)", "Kirby & The Amazing Mirror", 16),
            ("Legend of Zelda, The - The Minish Cap (USA)", "The Legend of Zelda: The Minish Cap", 16), ("Mario Kart - Super Circuit (USA)", "Mario Kart: Super Circuit", 4),
            ("Metroid Fusion (USA)", "Metroid Fusion", 8), ("Pokemon - Emerald Version (USA, Europe)", "Pokémon Emerald Version", 16),
            ("Pokemon - FireRed Version (USA)", "Pokémon FireRed Version", 16), ("Super Mario Advance 4 - Super Mario Bros. 3 (USA)", "Super Mario Advance 4: Super Mario Bros. 3", 8),
            ("WarioWare, Inc. - Mega Microgame$! (USA)", "WarioWare, Inc.: Mega Microgame$!", 8), ("Fire Emblem (USA)", "Fire Emblem", 16)],
    "snes": [("Chrono Trigger (USA)", "Chrono Trigger", 4), ("Donkey Kong Country (USA)", "Donkey Kong Country", 4), ("EarthBound (USA)", "EarthBound", 4),
             ("Super Metroid (Japan, USA)", "Super Metroid", 3), ("Legend of Zelda, The - A Link to the Past (USA)", "The Legend of Zelda: A Link to the Past", 1),
             ("Super Mario World (USA)", "Super Mario World", 1)],
}
EXT = {"gba": ".gba", "snes": ".sfc"}
# the SD card: console folders of games (ES-DE layout)
for sysf, games in GAMES.items():
    for fn, _, mb in games:
        sparse(os.path.join(SD, "Roms", sysf, fn + EXT[sysf]), mb * MB)
for fn, gb in [("Final Fantasy VII (USA) (Disc 1).chd", 0.52), ("Final Fantasy VII (USA) (Disc 2).chd", 0.5), ("Final Fantasy VII (USA) (Disc 3).chd", 0.49),
               ("Metal Gear Solid (USA) (Disc 1).chd", 0.46), ("Crash Bandicoot (USA).chd", 0.38), ("Spyro the Dragon (USA).chd", 0.41)]:
    sparse(os.path.join(SD, "Roms", "psx", fn), int(gb * GB))
for fn, gb in [("Shadow of the Colossus (USA).chd", 3.9), ("Kingdom Hearts (USA).chd", 3.1), ("Okami (USA).chd", 3.5), ("Final Fantasy X (USA).chd", 3.4)]:
    sparse(os.path.join(SD, "Roms", "ps2", fn), int(gb * GB))
for fn, gb in [("Metroid Prime (USA).rvz", 1.3), ("Super Mario Sunshine (USA).rvz", 1.1), ("The Legend of Zelda - The Wind Waker (USA).rvz", 1.2)]:
    sparse(os.path.join(SD, "Roms", "gc", fn), int(gb * GB))
for fn, mb in [("Super Mario 64 (USA).z64", 8), ("Mario Kart 64 (USA).z64", 12), ("GoldenEye 007 (USA).z64", 12)]:
    sparse(os.path.join(SD, "Roms", "n64", fn), mb * MB)
for fn, gb in [("Monster Hunter Freedom Unite (USA).iso", 1.6), ("God of War - Chains of Olympus (USA).iso", 1.5)]:
    sparse(os.path.join(SD, "Roms", "psp", fn), int(gb * GB))
for fn, mb in [("Sonic the Hedgehog 2 (World).md", 1), ("Streets of Rage 2 (USA).md", 2)]:
    sparse(os.path.join(SD, "Roms", "genesis", fn), mb * MB)
# internal storage: Switch games, updates, downloads and the usual Android folders
for fn, gb in [("The Legend of Zelda - Tears of the Kingdom [0100F2C0115B6000][v0].nsp", 16.3), ("Mario Kart 8 Deluxe [0100152000022000][v0].nsp", 6.9),
               ("Super Mario Odyssey [0100000000010000][v0].nsp", 5.6), ("Pokemon Scarlet [0100A3D008C5C000][v0].nsp", 7.1),
               ("Metroid Dread [010093801237C000][v0].nsp", 4.3), ("Animal Crossing - New Horizons [01006F8002326000][v0].nsp", 6.6)]:
    sparse(os.path.join(INT, "Roms", "switch", fn), int(gb * GB))
for fn, gb in [("Tears of the Kingdom [0100F2C0115B6800][v393216] Update.nsp", 1.9), ("Mario Kart 8 Deluxe [0100152000022800][v1966080] Update.nsp", 4.1)]:
    sparse(os.path.join(INT, "Roms", "switch", "Updates", fn), int(gb * GB))
sparse(os.path.join(INT, "Roms", "switch", "Kirby\u2122 Star Allies [01007E3006DDA000][v0].nsp"), int(2.9 * GB))
sparse(os.path.join(INT, "Roms", "switch", "01007EF00011E000", "cheats.txt"), 5 * 1024)
sparse(os.path.join(INT, "Download", "Firmware.22.5.0.zip"), 380 * MB)
sparse(os.path.join(INT, "Download", "Pokemon - Emerald Version (USA, Europe).zip"), 7 * MB)
for i in range(40):
    sparse(os.path.join(INT, "DCIM", "Screenshots", "Screenshot_2026120%d-%04d.png" % (i % 8 + 1, i)), random.randint(900, 2600) * 1024)
for i in range(6):
    sparse(os.path.join(INT, "Movies", "Clip %d.mp4" % (i + 1)), random.randint(80, 420) * MB)
sparse(os.path.join(INT, "Android", "data", "org.es_de.frontend", "files", "cache.bin"), 900 * MB)
sparse(os.path.join(INT, "Android", "obb", "com.example.game", "main.obb"), 2 * GB)
sparse(os.path.join(INT, "ES-DE", "downloaded_media", "gba", "covers", "cache.bin"), 340 * MB)
sparse(os.path.join(INT, "Documents", "ROM Tools crash report.txt"), 3 * 1024)
sparse(os.path.join(INT, "Music", "Playlist.m3u"), 2 * 1024)

# ---- the box art: a sample cover for each game, in a LaunchBox-style Metadata.zip
shutil.rmtree(NET, ignore_errors=True)
os.makedirs(NET)
FB = "/usr/share/fonts/opentype/inter/Inter-Black.otf"
FS = "/usr/share/fonts/opentype/inter/Inter-SemiBold.otf"
PLAT = {"gba": "Nintendo Game Boy Advance", "snes": "Super Nintendo Entertainment System"}


def cover(path, title, sysf, idx):
    W, H = (240, 240) if sysf == "snes" else (240, 240)
    hue = (idx * 0.137 + (0.55 if sysf == "snes" else 0.0)) % 1.0
    im = Image.new("RGB", (W, H))
    d = ImageDraw.Draw(im)
    for y in range(H):
        r, g, b = colorsys.hsv_to_rgb(hue, 0.65, 0.95 - 0.55 * y / H)
        d.line([(0, y), (W, y)], fill=(int(r * 255), int(g * 255), int(b * 255)))
    # a few soft shapes so each cover looks different
    for k in range(5):
        cx, cy, rr = random.randint(0, W), random.randint(0, H), random.randint(30, 110)
        r, g, b = colorsys.hsv_to_rgb((hue + 0.08 * k) % 1, 0.4, 1.0)
        d.ellipse([cx - rr, cy - rr, cx + rr, cy + rr], outline=(int(r * 255), int(g * 255), int(b * 255)), width=3)
    band = (18, 18, 24) if sysf == "gba" else (235, 235, 240)
    d.rectangle([0, 0, W, 30], fill=band)
    d.text((10, 6), "GAME BOY ADVANCE" if sysf == "gba" else "SUPER NINTENDO", font=ImageFont.truetype(FS, 15), fill=(240, 240, 240) if sysf == "gba" else (30, 30, 40))
    words, lines, cur = title.replace(":", "").split(), [], ""
    f = ImageFont.truetype(FB, 30)
    for w in words:
        t = (cur + " " + w).strip()
        if d.textlength(t, font=f) > W - 28 and cur:
            lines.append(cur); cur = w
        else:
            cur = t
    lines.append(cur)
    y = H - 22 - 36 * len(lines)
    for ln in lines:
        d.text((15, y + 2), ln, font=f, fill=(0, 0, 0))
        d.text((13, y), ln, font=f, fill=(255, 255, 255))
        y += 36
    with open(path, "wb") as o:
        o.write(b"P6 %d %d 255\n" % (W, H) + im.tobytes())


xml = ['<?xml version="1.0" encoding="utf-8"?>', "<LaunchBox>"]
gid = 0
for sysf, games in GAMES.items():
    for i, (fn, title, _) in enumerate(games):
        gid += 1
        if sysf == "gba" and i == 11:
            continue   # one game without box art: shows its placeholder
        name = title.replace("&", "&amp;")
        xml.append("  <Game><Name>%s</Name><DatabaseID>%d</DatabaseID><Platform>%s</Platform></Game>" % (name, gid, PLAT[sysf]))
        img = "%08x-show.jpg" % gid
        xml.append("  <GameImage><DatabaseID>%d</DatabaseID><FileName>%s</FileName><Type>Box - Front</Type><Region>North America</Region></GameImage>" % (gid, img))
        cover(os.path.join(NET, img), title, sysf, i)
xml.append("</LaunchBox>")
with zipfile.ZipFile(os.path.join(NET, "Metadata.zip"), "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("Metadata.xml", "\n".join(xml).encode("utf-8"))
print("ok", R, NET)
