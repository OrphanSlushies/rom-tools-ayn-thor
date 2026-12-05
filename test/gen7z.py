import os, random, sys, struct
sys.path.insert(0, os.path.dirname(__file__))
import mk7z
out = sys.argv[1]; os.makedirs(out, exist_ok=True)
random.seed(7)
def rom(n):   # semi-compressible "ROM" data
    b = bytearray()
    while len(b) < n:
        if random.random() < 0.5: b += bytes(random.getrandbits(8) for _ in range(random.randint(1, 64)))
        else:
            if len(b) > 300:
                s = random.randint(0, len(b) - 270); b += b[s:s + random.randint(2, 270)]
            else: b += b'\x00' * 40
    return bytes(b[:n])
def x86(n):
    b = bytearray(rom(n))
    for i in range(0, n - 5, 37): b[i] = 0xE8; b[i + 4] = random.choice([0, 0xff])
    return bytes(b)
def arm(n):
    b = bytearray(rom(n))
    for i in range(0, n - 4, 16): b[i + 3] = 0xEB
    return bytes(b)
files = [('Game (USA)/Game (USA).cue', b'FILE "Game (USA).bin" BINARY\n'), ('Game (USA)/Game (USA).bin', rom(300000)),
         ('Game (USA)/empty.txt', b''), ('Game (USA)/sub', None), ('Ünïcode ゲーム.gba', rom(5000))]
mk7z.write(out + '/lzma2.7z', files, 'lzma2')
mk7z.write(out + '/lzma.7z', files, 'lzma')
mk7z.write(out + '/enc.7z', files, 'lzma2', encoded=True)
mk7z.write(out + '/copy.7z', files, 'copy')
mk7z.write(out + '/deflate.7z', files, 'deflate')
mk7z.write(out + '/bcj.7z', [('a.exe', x86(400000))], 'bcj')
mk7z.write(out + '/arm.7z', [('a.bin', arm(200000))], 'arm')
mk7z.write(out + '/delta.7z', [('a.wav', rom(100000))], 'delta')
mk7z.write(out + '/big.7z', [('big.iso', rom(12_000_000))], 'lzma2', dict_size=1 << 20)   # 12x the window: wraps
mk7z.write(out + '/bigl.7z', [('big.iso', rom(6_000_000))], 'lzma', dict_size=1 << 18)
mk7z.write(out + '/split.7z', files, 'lzma2', encoded=True, split=100000)
# expected contents
import json
exp = {n: (d.hex() if d is not None and len(d) < 100 else (None if d is None else __import__('zlib').crc32(d))) for n, d in files}
json.dump({'files': {n: (None if d is None else [len(d), __import__('zlib').crc32(d)]) for n, d in files}}, open(out + '/expected.json', 'w'))
