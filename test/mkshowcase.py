# Realistic-looking Downloads folder for README screenshots (sparse files: big sizes, no disk use).
import os, sys, shutil, struct, zlib, time, random, lzma, subprocess
here = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, here)
R = sys.argv[1]
subprocess.run([sys.executable, os.path.join(here, "mkfake.py"), R], check=True, capture_output=True)
dl = R + "/storage/emulated/0/Download"
shutil.rmtree(dl); os.makedirs(dl)
MB = 1 << 20; GB = 1 << 30
def sparse(name, size):
    with open(os.path.join(dl, name), "wb") as f: f.truncate(size)
import mk7z, mkrar
random.seed(9)
sparse("Super Mario Advance 4 - Super Mario Bros. 3 (USA).gba", 8 * MB)
sparse("The Legend of Zelda - Tears of the Kingdom [0100F2C0115B6000][v0].nsp", 16_700 * MB)
sparse("Metroid Prime (USA).rvz", 1_320 * MB)
sparse("Crash Bandicoot (USA) PSX.chd", 380 * MB)
sparse("Mystery Download.bin", 3 * MB)
sparse("Sonic Mania Plus.nsp.crdownload", 210 * MB)
import zipfile
def rnd(n): return bytes(random.getrandbits(8) for _ in range(n // 4)) * 2 + b"\0" * (n - (n // 4) * 2)
with zipfile.ZipFile(dl + "/Chrono Trigger (USA).zip", "w", zipfile.ZIP_DEFLATED) as z: z.writestr("Chrono Trigger (USA).sfc", rnd(4 * MB))
with zipfile.ZipFile(dl + "/Pokemon - Emerald Version (USA, Europe).zip", "w", zipfile.ZIP_DEFLATED) as z: z.writestr("Pokemon - Emerald Version (USA, Europe).gba", os.urandom(16 * MB))
with zipfile.ZipFile(dl + "/sf2.zip", "w") as z: z.writestr("sf2_30a.bin", os.urandom(3 * MB))
# 7z sets: real archives (contents compress to almost nothing), padded at the end to a realistic size
def pad(path, size):
    with open(path, "r+b") as f: f.truncate(size)
mk7z.write(dl + "/Final Fantasy VII (USA) (Disc 1).7z", [("Final Fantasy VII (USA) (Disc 1).cue", b'FILE "x.bin" BINARY\n'), ("Final Fantasy VII (USA) (Disc 1) PSX.bin", b"\0" * (690 * MB))], "lzma2", dict_size=1 << 24)
pad(dl + "/Final Fantasy VII (USA) (Disc 1).7z", 365 * MB)
mk7z.write(dl + "/Pokemon Ruby Version (USA).7z", [("Pokemon Ruby Version (USA).gba", b"\0" * (16 * MB))], "lzma2")
pad(dl + "/Pokemon Ruby Version (USA).7z", 6 * MB)
mk7z.write(dl + "/Shining Force (USA).7z", [("x.md", b"abc" * 1000)], "copy")
p = dl + "/Shining Force (USA).7z"; b = bytearray(open(p, "rb").read()); i = b.rfind(b"\x01\x00")
b[i:i + 2] = b"\x03\x04"; b.insert(i + 2, 2); b.insert(i + 3, 2)
hdr = bytes(b[32 + struct.unpack_from("<Q", b, 12)[0]:])
b[28:32] = struct.pack("<I", zlib.crc32(hdr)); b[20:28] = struct.pack("<Q", len(hdr)); b[8:12] = struct.pack("<I", zlib.crc32(bytes(b[12:32])))
open(p, "wb").write(b)
# multi-part RAR5 sets, stored, with sparse data areas
def vint(v):
    out = bytearray()
    while True:
        x = v & 0x7f; v >>= 7; out.append(x | (0x80 if v else 0))
        if not v: return bytes(out)
def hdr5(body):
    sz = vint(len(body)); return struct.pack("<I", zlib.crc32(sz + body)) + sz + body
def crc_zeros(n):
    c = 0; blk = b"\0" * (64 * MB)
    while n: k = min(n, len(blk)); c = zlib.crc32(blk[:k], c); n -= k
    return c
def stored_rar_set(base, name, size, parts, keep=None):
    per = size // parts; crc = crc_zeros(size)
    for vi in range(parts):
        piece = per if vi < parts - 1 else size - per * (parts - 1)
        before, after = vi > 0, vi < parts - 1
        nm = name.encode()
        fields = vint(4) + vint(size) + vint(0x20) + struct.pack("<I", crc if not after else 0) + vint(0) + vint(1) + vint(len(nm)) + nm
        hf = 2 | (0x08 if before else 0) | (0x10 if after else 0)
        p = dl + "/%s.part%d.rar" % (base, vi + 1)
        with open(p, "wb") as f:
            f.write(b"Rar!\x1a\x07\x01\x00" + hdr5(vint(1) + vint(0) + vint(1)))
            f.write(hdr5(vint(2) + vint(hf) + vint(piece) + fields))
            f.seek(piece, 1)
            f.write(hdr5(vint(5) + vint(0) + vint(1 if after else 0)))
        if keep is not None and vi + 1 not in keep: os.remove(p)
stored_rar_set("Mario Kart 8 Deluxe [0100152000022000]", "Mario Kart 8 Deluxe [0100152000022000].nsp", 6_900 * MB, 4)
stored_rar_set("Metroid Prime 2 - Echoes (USA)", "Metroid Prime 2 - Echoes (USA).rvz", 1_400 * MB, 3)
stored_rar_set("Gran Turismo 4 (USA)", "Gran Turismo 4 (USA).iso", 7_200 * MB, 5, keep={1, 2, 3})
old = time.time() - 600
for f in os.listdir(dl): os.utime(dl + "/" + f, (old, old))
print("ok")
