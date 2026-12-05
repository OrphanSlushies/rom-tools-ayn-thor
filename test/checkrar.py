import os, sys, zlib, json, subprocess
d, exe = sys.argv[1], sys.argv[2]
T = json.load(open(d + '/rar.json')); allok = True
for name, t in T.items():
    o = d + '/out_' + name; subprocess.run(['rm', '-rf', o]); os.makedirs(o)
    r = subprocess.run([exe, 'x', o] + t['vols'], capture_output=True, text=True, timeout=120)
    ok = r.returncode == 0
    for n, v in t['files'].items():
        p = os.path.join(o, n)
        if v is None: ok &= os.path.isdir(p)
        else: ok &= os.path.isfile(p) and os.path.getsize(p) == v[0] and zlib.crc32(open(p, 'rb').read()) == v[1]
    allok &= ok
    print('%-9s %s %s' % (name, 'PASS' if ok else 'FAIL', (r.stdout.strip().splitlines() or [r.stderr[-200:]])[-1]))
print('ALL PASS' if allok else 'SOME FAILED')
