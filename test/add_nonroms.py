# everyday downloads that must not be moved (v1.2.4)
import os, sys, time, zipfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import mk7z
dl = sys.argv[1] + "/storage/emulated/0/Download"
for n, size in [("IMG_20261125_101500.jpg", 3_400_000), ("Lease Agreement.pdf", 820_000), ("Trip video.mp4", 250_000_000),
                ("Spotify.apk", 70_000_000), ("Song.mp3.crdownload", 4_000_000), ("Unknown Thing.bin", 2_000_000)]:
    with open(os.path.join(dl, n), "wb") as f: f.truncate(size)
with zipfile.ZipFile(dl + "/Tax Documents.zip", "w") as z: z.writestr("w2.pdf", b"%PDF" * 1000); z.writestr("notes.txt", b"hi")
mk7z.write(dl + "/Recipes.7z", [("recipes/pasta.txt", b"boil water" * 100)], "lzma2")
old = time.time() - 600
for f in os.listdir(dl): os.utime(os.path.join(dl, f), (old, old))
