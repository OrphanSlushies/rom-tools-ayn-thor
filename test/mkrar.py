# Writes RAR5 and RAR4 test archives (stored and compressed) to exercise the unpacker.
# The compressor is a simple greedy LZ + canonical Huffman encoder written from the format description.
import struct, zlib, heapq, random

class BW:
    def __init__(s): s.out = bytearray(); s.acc = 0; s.n = 0
    def put(s, v, n):
        for i in range(n - 1, -1, -1):
            s.acc = (s.acc << 1) | ((v >> i) & 1); s.n += 1
            if s.n == 8: s.out.append(s.acc); s.acc = 0; s.n = 0
    def align(s):
        while s.n: s.put(0, 1)
    def bits(s): return len(s.out) * 8 + s.n

def huff_lengths(freq, maxlen=15):
    syms = [i for i, f in enumerate(freq) if f]
    L = [0] * len(freq)
    if not syms: return L
    if len(syms) == 1: L[syms[0]] = 1; return L
    while True:
        h = [(freq[i], i, None) for i in syms]; heapq.heapify(h); cnt = len(freq) + 1000
        nodes = {}
        while len(h) > 1:
            a = heapq.heappop(h); b = heapq.heappop(h); cnt += 1
            nodes[cnt] = (a, b); heapq.heappush(h, (a[0] + b[0], cnt, (a, b)))
        def walk(n, d):
            if n[2] is None: L[n[1]] = d
            else: walk(n[2][0], d + 1); walk(n[2][1], d + 1)
        walk(h[0], 0)
        if max(L) <= maxlen: return L
        freq = [(f + 1) // 2 if f else 0 for f in freq]; L = [0] * len(freq)

def canon(L):
    codes = [None] * len(L); code = 0
    for ln in range(1, 16):
        for i, l in enumerate(L):
            if l == ln: codes[i] = (code, ln); code += 1
        code <<= 1
    return codes

def put_bc(w, bl):
    for l in bl:
        w.put(l, 4)
        if l == 15: w.put(0, 4)

def encode_lengths(w, table, old=None):
    """table code lengths through the 20-symbol 'bit length' code; uses zero runs (18/19)"""
    vals = [(t - (old[i] if old else 0)) & 15 for i, t in enumerate(table)] if old is not None else table
    syms = []; i = 0
    while i < len(vals):
        if vals[i] == 0 and old is None:
            j = i
            while j < len(vals) and vals[j] == 0 and j - i < 138: j += 1
            run = j - i
            if run >= 11: syms.append((19, run - 11, 7)); i = j; continue
            if run >= 3: syms.append((18, run - 3, 3)); i = j; continue
        syms.append((vals[i], None, 0)); i += 1
    f = [0] * 20
    for s in syms: f[s[0]] += 1
    bl = huff_lengths(f); c = canon(bl)
    put_bc(w, bl)
    for s, extra, nb in syms:
        w.put(*c[s])
        if nb: w.put(extra, nb)

def lz(data, start, end, maxlen=200, window=1 << 20):
    """greedy matches over data[start:end] (history from data[:start]); yields ('lit',b) / ('match',len,dist)"""
    table = {}
    for p in range(max(0, start - window), start - 2):
        table.setdefault(data[p:p + 3], []).append(p)
    i = start
    while i < end:
        best = (0, 0)
        key = data[i:i + 3]
        if i + 3 <= end:
            for p in reversed(table.get(key, [])[-16:]):
                if i - p > window: break
                l = 0
                while l < maxlen and i + l < end and data[p + l] == data[i + l]: l += 1
                if l > best[0]: best = (l, i - p)
        for k in range(i, i + max(1, best[0]) if best[0] >= 3 else i + 1):
            if k + 3 <= end: table.setdefault(data[k:k + 3], []).append(k)
        if best[0] >= 3: yield ('match', best[0], best[1]); i += best[0]
        else: yield ('lit', data[i]); i += 1

# ---------------------------------------------------------------- RAR5 compressor
def r5_lenslot(L):
    if L < 10: return L - 2, 0, 0
    for slot in range(8, 64):
        lb = slot // 4 - 1; base = 2 + ((4 | (slot & 3)) << lb)
        if base <= L < base + (1 << lb): return slot, L - base, lb
def r5_distslot(D):
    v = D - 1
    if v < 4: return v, 0, 0
    for ds in range(4, 64):
        db = ds // 2 - 1; base = (2 | (ds & 1)) << db
        if base <= v < base + (1 << db): return ds, v - base, db

def r5_compress(data, start, end, filters=(), rnd=None, st=None):
    """returns packed bytes for one file (data[start:end], history before start). filters: (offset,len,type,channels)"""
    rnd = rnd or random.Random(1)
    toks = []
    st = st if st is not None else {}
    od = st.get('od', [0, 0, 0, 0]); lastlen = st.get('last', 0)
    flt = sorted(filters)
    stream = list(lz(data, start, end))
    pos = start
    for f in flt: toks.append(('filter', f[0], f[1], f[2], f[3]))   # announced up front, block start relative to here
    for t in stream:
        if t[0] == 'lit': toks.append(t); pos += 1; continue
        L, D = t[1], t[2]
        if D == od[0] and L == lastlen and rnd.random() < 0.8:
            toks.append(('last',)); pos += L; continue
        if D in od and rnd.random() < 0.8:
            i = od.index(D); od.pop(i); od.insert(0, D); lastlen = L
            toks.append(('rep', i, L)); pos += L; continue
        adj = (D > 0x100) + (D > 0x2000) + (D > 0x40000)
        if L - adj < 2: toks += [('lit', data[pos + k]) for k in range(L)]; pos += L; continue
        od = [D] + od[:3]; lastlen = L
        toks.append(('match', L - adj, D)); pos += L
    st['od'] = od; st['last'] = lastlen
    # frequencies
    fL = [0] * 306; fD = [0] * 64; fLD = [0] * 16; fR = [0] * 44
    for t in toks:
        if t[0] == 'lit': fL[t[1]] += 1
        elif t[0] == 'filter': fL[256] += 1
        elif t[0] == 'last': fL[257] += 1
        elif t[0] == 'rep': fL[258 + t[1]] += 1; fR[r5_lenslot(t[2])[0]] += 1
        else:
            fL[262 + r5_lenslot(t[1])[0]] += 1
            ds, ex, db = r5_distslot(t[2]); fD[ds] += 1
            if db >= 4: fLD[ex & 15] += 1
    tables = huff_lengths(fL) + huff_lengths(fD) + huff_lengths(fLD) + huff_lengths(fR)
    cL = canon(tables[:306]); cD = canon(tables[306:370]); cLD = canon(tables[370:386]); cR = canon(tables[386:430])
    body = BW()
    encode_lengths(body, tables)
    for t in toks:
        if t[0] == 'lit': body.put(*cL[t[1]])
        elif t[0] == 'last': body.put(*cL[257])
        elif t[0] == 'filter':
            body.put(*cL[256])
            for v in (t[1], t[2]):
                nb = 1 if v < 256 else 2 if v < 65536 else 3 if v < 1 << 24 else 4
                body.put(nb - 1, 2)
                for i in range(nb): body.put((v >> (8 * i)) & 255, 8)
            body.put(t[3], 3)
            if t[3] == 0: body.put(t[4] - 1, 5)
        elif t[0] == 'rep':
            body.put(*cL[258 + t[1]]); s, ex, lb = r5_lenslot(t[2]); body.put(*cR[s])
            if lb: body.put(ex, lb)
        else:
            s, ex, lb = r5_lenslot(t[1]); body.put(*cL[262 + s])
            if lb: body.put(ex, lb)
            ds, dex, db = r5_distslot(t[2]); body.put(*cD[ds])
            if db >= 4:
                if db > 4: body.put(dex >> 4, db - 4)
                body.put(*cLD[dex & 15])
            elif db: body.put(dex, db)
    nbits = body.bits(); body.align()
    payload = bytes(body.out)
    bbits = nbits - (len(payload) - 1) * 8
    size = len(payload)
    bc = 1 if size < 256 else 2 if size < 65536 else 3
    flags = (bbits - 1) | ((bc - 1) << 3) | 0x40 | 0x80
    cs = (0x5a ^ flags ^ size ^ (size >> 8) ^ (size >> 16)) & 0xff
    return bytes([flags, cs]) + size.to_bytes(bc, 'little') + payload

# filters as the decoder applies them (used to make the expected output)
def f_e8(buf, off, e9, rar5=True):
    b = bytearray(buf); FS = 0x1000000; cur = 0
    while cur + 4 < len(b):
        c = b[cur]; cur += 1
        if c == 0xe8 or (e9 and c == 0xe9):
            o = ((cur + off) % FS) if rar5 else (cur + off)
            a = struct.unpack_from('<I', b, cur)[0]
            if a & 0x80000000:
                if ((a + o) & 0x80000000) == 0: struct.pack_into('<I', b, cur, (a + FS) & 0xffffffff)
            elif ((a - FS) & 0x80000000) != 0: struct.pack_into('<I', b, cur, (a - o) & 0xffffffff)
            cur += 4
    return bytes(b)
def f_delta(buf, ch):
    out = bytearray(len(buf)); sp = 0
    for c in range(ch):
        prev = 0
        for d in range(c, len(buf), ch): prev = (prev - buf[sp]) & 255; out[d] = prev; sp += 1
    return bytes(out)
def f_arm(buf, off):
    b = bytearray(buf)
    for cur in range(0, len(b) - 3, 4):
        if b[cur + 3] == 0xeb:
            o = b[cur] | b[cur + 1] << 8 | b[cur + 2] << 16
            o = (o - (off + cur) // 4) & 0xffffffff
            b[cur] = o & 255; b[cur + 1] = (o >> 8) & 255; b[cur + 2] = (o >> 16) & 255
    return bytes(b)

# ---------------------------------------------------------------- RAR4 compressor (LZ mode)
LDEC = [0,1,2,3,4,5,6,7,8,10,12,14,16,20,24,28,32,40,48,56,64,80,96,112,128,160,192,224]
LBITS = [0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5]
SDDEC = [0,4,8,16,32,64,128,192]; SDBITS = [2,2,3,4,5,6,6,6]
DDEC, DBITS = [], []
_d = 0
for i, c in enumerate([4,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,14,0,12]):
    for _ in range(c): DDEC.append(_d); DBITS.append(i); _d += 1 << i
def lslot(L, base):   # base 3 for matches, 2 for reps
    v = L - base
    for i in range(27, -1, -1):
        if LDEC[i] <= v < LDEC[i] + (1 << LBITS[i]): return i, v - LDEC[i]
def dslot(D):
    v = D - 1
    for i in range(59, -1, -1):
        if DDEC[i] <= v: return i, v - DDEC[i]

def r3_compress(data, start, end, newtable=True, rnd=None, st=None):
    rnd = rnd or random.Random(2)
    st = st if st is not None else {}
    toks = []; od = st.get('od', [0, 0, 0, 0]); lastlen = st.get('last', 0); pos = start
    for t in lz(data, start, end, maxlen=255, window=1 << 20):
        if t[0] == 'lit': toks.append(t); pos += 1; continue
        L, D = t[1], t[2]
        if D == od[0] and L == lastlen and rnd.random() < 0.8: toks.append(('last',)); pos += L; continue
        if D in od and L >= 2 and L - 2 < 256 and rnd.random() < 0.8:
            i = od.index(D); od.pop(i); od.insert(0, D); lastlen = L; toks.append(('rep', i, L)); pos += L; continue
        adj = (D >= 0x2000) + (D >= 0x40000)
        if L - adj < 3 or L - adj - 3 > 255: toks += [('lit', data[pos + k]) for k in range(L)]; pos += L; continue
        od = [D] + od[:3]; lastlen = L; toks.append(('match', L - adj, D)); pos += L
    st['od'] = od; st['last'] = lastlen
    # a few short (length 2) matches: replace pairs of literals that repeat within 256
    fL = [0] * 299; fD = [0] * 60; fLD = [0] * 17; fR = [0] * 28
    for t in toks:
        if t[0] == 'lit': fL[t[1]] += 1
        elif t[0] == 'last': fL[258] += 1
        elif t[0] == 'rep': fL[259 + t[1]] += 1; fR[lslot(t[2], 2)[0]] += 1
        else:
            fL[271 + lslot(t[1], 3)[0]] += 1; dn, ex = dslot(t[2]); fD[dn] += 1
            if dn > 9: fLD[ex & 15] += 1
    fL[256] += 1
    tables = huff_lengths(fL) + huff_lengths(fD) + huff_lengths(fLD) + huff_lengths(fR)
    cL = canon(tables[:299]); cD = canon(tables[299:359]); cLD = canon(tables[359:376]); cR = canon(tables[376:404])
    w = BW()
    w.put(0, 1); w.put(0, 1)   # LZ block, fresh table
    encode_lengths(w, tables, old=[0] * 404)
    for t in toks:
        if t[0] == 'lit': w.put(*cL[t[1]])
        elif t[0] == 'last': w.put(*cL[258])
        elif t[0] == 'rep':
            w.put(*cL[259 + t[1]]); s, ex = lslot(t[2], 2); w.put(*cR[s])
            if LBITS[s]: w.put(ex, LBITS[s])
        else:
            s, ex = lslot(t[1], 3); w.put(*cL[271 + s])
            if LBITS[s]: w.put(ex, LBITS[s])
            dn, dex = dslot(t[2]); w.put(*cD[dn]); bits = DBITS[dn]
            if bits:
                if dn > 9:
                    if bits > 4: w.put(dex >> 4, bits - 4)
                    w.put(*cLD[dex & 15])
                else: w.put(dex, bits)
    w.put(*cL[256]); w.put(1, 2)   # end of file; the next file (solid) starts with new tables
    w.align()
    return bytes(w.out)

# ---------------------------------------------------------------- containers
def vint(v):
    out = bytearray()
    while True:
        b = v & 0x7f; v >>= 7
        out.append(b | (0x80 if v else 0))
        if not v: return bytes(out)
def r5hdr(body):
    sz = vint(len(body)); return struct.pack('<I', zlib.crc32(sz + body)) + sz + body
def rar5(path_base, files, solid=False, compress=True, split=0, dictn=3):
    """files: list of (name, data, filters). split: bytes per volume of packed data (0 = one file)"""
    hist = b''.join(d for _, d, _ in files if d is not None) if solid else None
    entries = []; off = 0; sst = {}
    for i, (name, data, flt) in enumerate(files):
        if data is None: entries.append((name, None, None, 0, 0)); continue
        if compress:
            if solid: packed = r5_compress(hist, off, off + len(data), flt, st=sst)
            else: packed = r5_compress(data, 0, len(data), flt)
            method = 3
        else: packed, method = data, 0
        out = expected_r5(hist if solid else data, off if solid else 0, len(data), flt) if compress else data
        entries.append((name, packed, out, method, 1 if (solid and i > 0 and compress) else 0))
        off += len(data)
    # build volumes: split each file's packed data into pieces
    vols = [[]]; room = split or 1 << 60
    for name, packed, out, method, sol in entries:
        if packed is None: vols[-1].append(('dir', name)); continue
        rest = packed; first = True
        while True:
            take = rest[:room] if split else rest
            rest = rest[len(take):]
            vols[-1].append(('file', name, take, out, method, sol, not first, bool(rest)))
            first = False
            if not rest: break
            vols.append([])
    paths = []
    for vi, items in enumerate(vols):
        b = bytearray(b'Rar!\x1a\x07\x01\x00')
        af = (4 if solid else 0) | (1 if len(vols) > 1 else 0)
        b += r5hdr(vint(1) + vint(0) + vint(af))
        for it in items:
            if it[0] == 'dir':
                fields = vint(1) + vint(0) + vint(0x10) + vint(0) + vint(0) + vint(len(it[1].encode())) + it[1].encode()
                b += r5hdr(vint(2) + vint(0) + fields)
                continue
            _, name, piece, out, method, sol, before, after = it
            ci = 0 | (0x40 if sol else 0) | (method << 7) | (dictn << 10)
            nm = name.encode()
            fields = vint(4) + vint(len(out)) + vint(0x20) + struct.pack('<I', zlib.crc32(out)) + vint(ci) + vint(1) + vint(len(nm)) + nm
            hf = 2 | (0x08 if before else 0) | (0x10 if after else 0)
            b += r5hdr(vint(2) + vint(hf) + vint(len(piece)) + fields) + piece
        b += r5hdr(vint(5) + vint(0) + vint(1 if vi < len(vols) - 1 else 0))
        p = path_base + ('.part%d.rar' % (vi + 1) if len(vols) > 1 else '.rar')
        open(p, 'wb').write(b); paths.append(p)
    return paths, {e[0]: e[2] for e in entries}

def expected_r5(data, start, n, flt):
    out = bytearray(data[start:start + n])
    for (o, ln, typ, ch) in sorted(flt):
        blk = bytes(out[o:o + ln])
        if typ == 0: res = f_delta(blk, ch)
        elif typ in (1, 2): res = f_e8(blk, o, typ == 2)
        else: res = f_arm(blk, o)
        out[o:o + ln] = res
    return bytes(out)

def r4hdr(typ, flags, body):
    h = bytes([typ]) + struct.pack('<HH', flags, 7 + len(body)) + body
    return struct.pack('<H', zlib.crc32(h) & 0xffff) + h
def uni_name(name):
    w = name.encode('utf-16-le'); n = len(w) // 2
    ascii_part = name.encode('ascii', 'replace')
    enc = bytearray([0])   # high byte
    i = 0
    while i < n:
        flags = 0; chunk = bytearray()
        for k in range(4):
            if i < n:
                flags |= 2 << (6 - 2 * k); chunk += w[2 * i:2 * i + 2]; i += 1
        enc.append(flags); enc += chunk
    return ascii_part + b'\0' + bytes(enc)
def rar4(path_base, files, solid=False, compress=True, split=0, newstyle=True):
    hist = b''.join(d for _, d in files if d is not None) if solid else None
    items = []; off = 0; sst = {}
    for i, (name, data) in enumerate(files):
        if data is None: items.append((name, None, None, 0, False)); continue
        if compress: packed = r3_compress(hist, off, off + len(data), st=sst) if solid else r3_compress(data, 0, len(data))
        else: packed = data
        items.append((name, packed, data, 0x33 if compress else 0x30, solid and i > 0 and compress))
        off += len(data)
    vols = [[]]
    for name, packed, data, method, sol in items:
        if packed is None: vols[-1].append(('dir', name)); continue
        rest = packed; first = True
        while True:
            take = rest[:split] if split else rest; rest = rest[len(take):]
            vols[-1].append(('file', name, take, data, method, sol, not first, bool(rest), zlib.crc32(take)))
            first = False
            if not rest: break
            vols.append([])
    paths = []
    for vi, its in enumerate(vols):
        b = bytearray(b'Rar!\x1a\x07\x00')
        mf = (0x08 if solid else 0) | (0x01 if len(vols) > 1 else 0) | (0x10 if newstyle else 0) | (0x100 if vi == 0 else 0)
        b += r4hdr(0x73, mf, b'\0' * 6)
        for it in its:
            if it[0] == 'dir':
                nm = it[1].encode()
                b += r4hdr(0x74, 0x8000 | 0xe0, struct.pack('<IIBIIBBHI', 0, 0, 2, 0, 0, 20, 0x30, len(nm), 0x10) + nm)
                continue
            _, name, piece, data, method, sol, before, after, pcrc = it
            try: nm = name.encode('ascii'); uni = False
            except UnicodeEncodeError: nm = uni_name(name); uni = True
            fl = 0x8000 | (0x80) | (0x10 if sol else 0) | (0x01 if before else 0) | (0x02 if after else 0) | (0x200 if uni else 0)
            crc = pcrc if after else zlib.crc32(data)
            b += r4hdr(0x74, fl, struct.pack('<IIBIIBBHI', len(piece), len(data), 2, crc, 0, 29, method, len(nm), 0x20) + nm) + piece
        b += r4hdr(0x7b, 0x01 if vi < len(vols) - 1 else 0, b'')
        if len(vols) == 1: p = path_base + '.rar'
        elif newstyle: p = path_base + '.part%d.rar' % (vi + 1)
        else: p = path_base + ('.rar' if vi == 0 else '.r%02d' % (vi - 1))
        open(p, 'wb').write(b); paths.append(p)
    return paths, {n: d for n, d in files}
