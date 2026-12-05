import os, sys, zlib, json, subprocess
d = sys.argv[1]; exe = sys.argv[2]
exp = json.load(open(d + '/expected.json'))['files']
def run(name, vols, expect):
    o = d + '/out_' + name
    subprocess.run(['rm', '-rf', o]); os.makedirs(o)
    r = subprocess.run([exe, 'x', o] + vols, capture_output=True, text=True)
    ok = r.returncode == 0
    if ok and expect:
        for n, v in expect.items():
            p = os.path.join(o, n)
            if v is None: ok &= os.path.isdir(p)
            else: ok &= os.path.isfile(p) and os.path.getsize(p) == v[0] and zlib.crc32(open(p, 'rb').read()) == v[1]
    print('%-10s %s %s' % (name, 'PASS' if ok else 'FAIL', r.stdout.strip().splitlines()[-1] if r.stdout.strip() else r.stderr[-300:]))
    return ok
allok = True
for n in ['lzma2', 'lzma', 'enc', 'copy', 'deflate']: allok &= run(n, [d + '/%s.7z' % n], exp)
for n in ['bcj', 'arm', 'delta', 'big', 'bigl']: allok &= run(n, [d + '/%s.7z' % n], None)
parts = sorted(f for f in os.listdir(d) if f.startswith('split.7z.'))
allok &= run('split', [d + '/' + f for f in parts], exp)
print('ALL PASS' if allok else 'SOME FAILED')
