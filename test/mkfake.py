# Builds a fake Thor storage layout for the desktop test run.
import os, sys, zipfile, time, shutil
R = sys.argv[1]
shutil.rmtree(R, ignore_errors=True)
INT = R + "/storage/emulated/0"; SD = R + "/storage/3A1F-0C42"
dl = INT + "/Download"
for d in (dl, INT + "/Roms", SD + "/Roms"): os.makedirs(d, exist_ok=True)
def sparse(p, size):
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "wb") as f: f.truncate(size)
MB = 1 << 20
sparse(dl + "/Super Mario Advance 4 - Super Mario Bros. 3 (USA).gba", 8 * MB)
sparse(dl + "/The Legend of Zelda - Tears of the Kingdom [0100F2C0115B6000][v0].nsp", 16_700 * MB)
sparse(dl + "/Metroid Prime (USA).rvz", 1_320 * MB)
sparse(dl + "/Final Fantasy VII (USA) (Disc 1).7z", 512 * MB)
sparse(dl + "/Crash Bandicoot (USA) PSX.chd", 380 * MB)
sparse(dl + "/Mystery Download 2.bin", 3 * MB)
sparse(dl + "/Sonic Mania Plus.nsp.crdownload", 210 * MB)
with zipfile.ZipFile(dl + "/Chrono Trigger (USA).zip", "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("Chrono Trigger (USA).sfc", os.urandom(1024) * 4096)
    z.writestr("readme.txt", "hello")
with zipfile.ZipFile(dl + "/Pokemon - Emerald Version (USA, Europe).zip", "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("Pokemon - Emerald Version (USA, Europe).gba", b"\x00" * (16 * MB))
with zipfile.ZipFile(dl + "/sf2.zip", "w") as z:
    z.writestr("sf2_30a.bin", b"\x01" * 4096)
lib = {
  (SD, "gba"): 46, (SD, "snes"): 120, (SD, "psx"): 18, (SD, "n64"): 33, (SD, "gc"): 9, (SD, "nds"): 61,
  (SD, "genesis"): 75, (SD, "psp"): 12, (SD, "dreamcast"): 6, (SD, "ps2"): 7,
  (INT, "switch"): 14, (INT, "gba"): 3, (INT, "_Unsorted"): 2,
}
sizes = {"gba": 16, "snes": 3, "psx": 450, "n64": 32, "gc": 1300, "nds": 64, "genesis": 2, "psp": 900, "dreamcast": 1000, "ps2": 3500, "switch": 9000, "_Unsorted": 40}
for (base, sysn), n in lib.items():
    for i in range(n):
        sparse(f"{base}/Roms/{sysn}/Game {i+1:03d}.bin", sizes[sysn] * MB)
old = time.time() - 600
for root, dirs, files in os.walk(R):
    for f in files: os.utime(os.path.join(root, f), (old, old))
print(INT, SD)
# --- real .7z / .rar archives (v1.1.0)
sys_path = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, sys_path)
import random as _r, mk7z, mkrar
_r.seed(3)
def blob(n):
    b = bytearray()
    while len(b) < n:
        b += bytes(_r.getrandbits(8) for _ in range(_r.randint(1, 30))) if _r.random() < 0.5 else (b[-200:-100] if len(b) > 300 else b'\x22' * 50)
    return bytes(b[:n])
for f in ("Final Fantasy VII (USA) (Disc 1).7z",): os.remove(dl + "/" + f)
mk7z.write(dl + "/Pokemon Ruby Version (USA).7z", [("Pokemon Ruby Version (USA).gba", blob(400000)), ("readme.txt", b"enjoy")], "lzma2", encoded=True)
mk7z.write(dl + "/Final Fantasy VII (USA) (Disc 1) PSX.7z", [("Final Fantasy VII (USA) (Disc 1).cue", b'FILE "x.bin" BINARY\n'), ("Final Fantasy VII (USA) (Disc 1).bin", blob(900000))], "lzma2")
mkrar.rar5(dl + "/Metroid Prime 2 - Echoes (USA)", [("Metroid Prime 2 - Echoes (USA).rvz", blob(300000), ())], split=8000)
mkrar.rar4(dl + "/Mario Kart 8 Deluxe [NSP]", [("Mario Kart 8 Deluxe.nsp", blob(250000))], split=8000, newstyle=False)
mkrar.rar5(dl + "/Half Downloaded Game", [("Half.iso", blob(200000), ())], split=5000)
os.remove(dl + "/Half Downloaded Game.part2.rar")
# a 7z using a method the app doesn't support (BZip2 coder id), to show the "can't unpack" state
p = dl + "/Old Archive.7z"; mk7z.write(p, [("x.gba", b"abc" * 1000)], "copy")
b = bytearray(open(p, "rb").read()); i = b.rfind(b"\x01\x00")   # coder: flags=1, id=00 (Copy) -> make it BZip2
b[i:i + 2] = b"\x03\x04"; b.insert(i + 2, 2); b.insert(i + 3, 2)
import struct, zlib
hdr = bytes(b[32 + struct.unpack_from("<Q", b, 12)[0]:])
b[28:32] = struct.pack("<I", zlib.crc32(hdr)); b[20:28] = struct.pack("<Q", len(hdr)); b[8:12] = struct.pack("<I", zlib.crc32(bytes(b[12:32])))
open(p, "wb").write(b)
old2 = time.time() - 600
for f in os.listdir(dl): os.utime(dl + "/" + f, (old2, old2))
# --- duplicate handling (review): same name + size, different contents must both be kept
open(SD + "/Roms/gba/Dup Test (USA).gba", "wb").write(b"A" * 5000)
open(dl + "/Dup Test (USA).gba", "wb").write(b"B" * 5000)
open(SD + "/Roms/gba/Same Test (USA).gba", "wb").write(b"C" * 5000)
open(dl + "/Same Test (USA).gba", "wb").write(b"C" * 5000)
old3 = time.time() - 600
for f in os.listdir(dl): os.utime(dl + "/" + f, (old3, old3))
