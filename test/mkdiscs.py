"""fake disc images (real headers, filler bodies) in a Downloads folder, loose and inside .7z/.rar"""
import os, sys, struct, random
sys.path.insert(0, os.path.dirname(__file__))
import mk7z, mkrar
dl = sys.argv[1]; os.makedirs(dl, exist_ok=True)
rnd = random.Random(1)
def body(n): return bytes(rnd.getrandbits(8) for _ in range(256)) * (n // 256)
def gc():
    b = bytearray(body(200000)); b[0:6] = b'GALE01'; b[0x1c:0x20] = struct.pack('>I', 0xC2339F3D); return bytes(b)
def wii():
    b = bytearray(body(200000)); b[0:6] = b'RMGE01'; b[0x18:0x1c] = struct.pack('>I', 0x5D1C9EA3); return bytes(b)
def iso9660(sysid):
    b = bytearray(body(300000)); b[0x8000:0x8006] = b'\x01CD001'; b[0x8008:0x8008 + 32] = sysid.ljust(32).encode(); return bytes(b)
def psxbin():
    b = bytearray(body(400000)); b[0:12] = b'\x00' + b'\xff' * 10 + b'\x00'
    v = 16 * 2352 + 24; b[v:v + 6] = b'\x01CD001'; b[v + 7:v + 7 + 32] = b' PLAYSTATION'.ljust(32); return bytes(b)
melee = gc()
mk7z.write(dl + '/Super Smash Bros. Melee (USA) (En,Ja) (Rev 2).7z', [('Super Smash Bros. Melee (USA) (En,Ja) (Rev 2).iso', melee), ('readme.txt', b'hello')])
mkrar.rar5(dl + '/Mario Kart Wii (USA)', [('Mario Kart Wii (USA).iso', wii(), ())])
open(dl + '/Patapon (USA).iso', 'wb').write(iso9660('PSP GAME'))
open(dl + '/Crash Bandicoot (USA).bin', 'wb').write(psxbin())
open(dl + '/Random Backup.iso', 'wb').write(iso9660('LINUX'))
print('ok')
