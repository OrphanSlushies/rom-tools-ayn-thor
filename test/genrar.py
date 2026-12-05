import os, sys, random, json, zlib
sys.path.insert(0, os.path.dirname(__file__)); import mkrar
out = sys.argv[1]; os.makedirs(out, exist_ok=True)
rnd = random.Random(5)
def rom(n):
    b = bytearray()
    while len(b) < n:
        if rnd.random() < 0.5: b += bytes(rnd.getrandbits(8) for _ in range(rnd.randint(1, 40)))
        elif len(b) > 70000 and rnd.random() < 0.3:
            s = rnd.randint(0, len(b) - 70000); b += b[s:s + rnd.randint(3, 200)]   # far matches
        elif len(b) > 300:
            s = rnd.randint(max(0, len(b) - 3000), len(b) - 260); b += b[s:s + rnd.randint(3, 250)]
        else: b += b'\x11' * 30
    return bytes(b[:n])
def code(n):
    b = bytearray(rom(n))
    for i in range(0, n - 5, 29): b[i] = rnd.choice([0xe8, 0xe9])
    return bytes(b)
tests = {}
A, B, C = rom(150000), rom(90000), code(60000)
# RAR5
tests['r5store'] = mkrar.rar5(out + '/r5store', [('dir1', None, ()), ('dir1/a.gba', A, ()), ('Ünï ゲーム.nes', B, ())], compress=False)
tests['r5'] = mkrar.rar5(out + '/r5', [('a.bin', A, ()), ('b.bin', B, ())])
tests['r5solid'] = mkrar.rar5(out + '/r5solid', [('a.bin', A, ()), ('b.bin', A[1000:50000] + B, ())], solid=True)
tests['r5filt'] = mkrar.rar5(out + '/r5filt', [('c.exe', C, ((100, 20000, 1, 0), (30000, 8000, 2, 0), (40000, 9000, 0, 3), (50000, 6000, 3, 0)))])
tests['r5vol'] = mkrar.rar5(out + '/r5vol', [('a.bin', A, ()), ('b.bin', B, ())], split=8000)
tests['r5big'] = mkrar.rar5(out + '/r5big', [('big.iso', rom(3_000_000), ())], dictn=0)   # 128 KB dictionary
# RAR4
tests['r4store'] = mkrar.rar4(out + '/r4store', [('dir1', None), ('dir1/a.gba', A), ('Ünï ゲーム.nes', B)], compress=False)
tests['r4'] = mkrar.rar4(out + '/r4', [('a.bin', A), ('b.bin', B), ('Ünï ゲーム.nes', C)])
tests['r4solid'] = mkrar.rar4(out + '/r4solid', [('a.bin', A), ('b.bin', A[500:40000] + B)], solid=True)
tests['r4vol'] = mkrar.rar4(out + '/r4vol', [('a.bin', A), ('b.bin', B)], split=7000)
tests['r4old'] = mkrar.rar4(out + '/r4old', [('a.bin', A)], split=6000, newstyle=False)
exp = {k: {'vols': v[0], 'files': {n: (None if d is None else [len(d), zlib.crc32(d)]) for n, d in v[1].items()}} for k, v in tests.items()}
json.dump(exp, open(out + '/rar.json', 'w'))
print({k: len(v[0]) for k, v in tests.items()})
