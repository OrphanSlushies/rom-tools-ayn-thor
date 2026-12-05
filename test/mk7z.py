# Writes .7z test archives. The compressed streams come from Python's lzma/zlib, so the unpacker is
# checked against an independent encoder.
import lzma, zlib, struct, os, sys, random
def num(v):
    # 7z NUMBER encoding
    for n in range(9):
        if n == 8: return b'\xff' + struct.pack('<Q', v)
        if v < (1 << (7 * (n + 1))):
            first_bits = v >> (8 * n)
            mask = (0xff << (8 - n)) & 0xff
            return bytes([mask | first_bits]) + v.to_bytes(8, 'little')[:n]
def lzma2_prop(d):
    for p in range(41):
        if ((2 | (p & 1)) << (p // 2 + 11)) >= d: return p
def coder(cid, props=b''):
    return bytes([len(cid) | (0x20 if props else 0)]) + cid + ((num(len(props)) + props) if props else b'')
def lzma1(data, dict_size=1 << 20, lc=3, lp=0, pb=2):
    c = lzma.compress(data, format=lzma.FORMAT_RAW, filters=[{'id': lzma.FILTER_LZMA1, 'dict_size': dict_size, 'lc': lc, 'lp': lp, 'pb': pb}])
    return c, bytes([(pb * 5 + lp) * 9 + lc]) + struct.pack('<I', dict_size)
def pack(method, data, dict_size=1 << 20):
    """returns (packed bytes, folder bytes, list of out sizes)"""
    if method == 'lzma':
        c, pr = lzma1(data, dict_size)
        return c, num(1) + coder(b'\x03\x01\x01', pr), [len(data)]
    if method == 'lzma2':
        c = lzma.compress(data, format=lzma.FORMAT_RAW, filters=[{'id': lzma.FILTER_LZMA2, 'dict_size': dict_size}])
        return c, num(1) + coder(b'\x21', bytes([lzma2_prop(dict_size)])), [len(data)]
    if method == 'copy':
        return data, num(1) + coder(b'\x00'), [len(data)]
    if method == 'deflate':
        co = zlib.compressobj(9, zlib.DEFLATED, -15); c = co.compress(data) + co.flush()
        return c, num(1) + coder(b'\x04\x01\x08'), [len(data)]
    filt = {'bcj': (lzma.FILTER_X86, b'\x03\x03\x01\x03', {}, b''), 'arm': (lzma.FILTER_ARM, b'\x03\x03\x05\x01', {}, b''),
            'delta': (lzma.FILTER_DELTA, b'\x03', {'dist': 4}, b'\x03')}[method]
    f = dict(filt[2]); f['id'] = filt[0]
    c = lzma.compress(data, format=lzma.FORMAT_RAW, filters=[f, {'id': lzma.FILTER_LZMA2, 'dict_size': dict_size}])
    # coder 0 = filter (output = folder output), coder 1 = LZMA2 reading the packed stream; bind in0 <- out1
    folder = num(2) + coder(filt[1], filt[3]) + coder(b'\x21', bytes([lzma2_prop(dict_size)])) + num(0) + num(1)
    return c, folder, [len(data), len(data)]
def bits(vals):
    out = bytearray(); b = 0; m = 0x80
    for v in vals:
        if v: b |= m
        m >>= 1
        if not m: out.append(b); b = 0; m = 0x80
    if m != 0x80: out.append(b)
    return bytes(out)
def streams(packpos, packsizes, folders, outsizes, subs=None):
    s = b'\x06' + num(packpos) + num(len(packsizes)) + b'\x09' + b''.join(num(x) for x in packsizes) + b'\x00'
    s += b'\x07\x0b' + num(len(folders)) + b'\x00' + b''.join(folders) + b'\x0c' + b''.join(num(x) for o in outsizes for x in o)
    if subs is None:
        s += b'\x00'
    else:
        s += b'\x00'
        s += b'\x08\x0d' + b''.join(num(len(x)) for x in subs)
        s += b'\x09' + b''.join(num(sz) for x in subs for sz in [len(d) for d in x][:-1])
        s += b'\x0a\x01' + b''.join(struct.pack('<I', zlib.crc32(d)) for x in subs for d in x) + b'\x00'
    return s + b'\x00'
def write(path, files, method='lzma2', encoded=False, dict_size=1 << 20, split=0):
    """files: list of (name, data or None for a folder)"""
    with_stream = [(n, d) for n, d in files if d]
    data = b''.join(d for _, d in with_stream)
    c, folder, outs = pack(method, data, dict_size)
    hdr = b'\x01\x04' + streams(0, [len(c)], [folder], [outs], [[d for _, d in with_stream]])
    empty = [not d for _, d in files]
    names = b'\x00' + b''.join(n.encode('utf-16-le') + b'\0\0' for n, _ in files)
    fi = num(len(files))
    if any(empty):
        fi += b'\x0e' + num(len(bits(empty))) + bits(empty)
        ef = [d is not None for n, d in files if not d]    # empty file (b'') vs folder (None)
        fi += b'\x0f' + num(len(bits(ef))) + bits(ef)
    fi += b'\x11' + num(len(names)) + names + b'\x00'
    hdr += b'\x05' + fi + b'\x00'
    body = c
    if encoded:
        hc, hpr = lzma1(hdr, 1 << 16)
        enc = b'\x17' + streams(len(c), [len(hc)], [num(1) + coder(b'\x03\x01\x01', hpr)], [[len(hdr)]])
        # folder CRC for the encoded header
        enc = enc[:-1]
        enc = b'\x17' + streams(len(c), [len(hc)], [num(1) + coder(b'\x03\x01\x01', hpr)], [[len(hdr)]])[:-2] + b'\x0a\x01' + struct.pack('<I', zlib.crc32(hdr)) + b'\x00\x00'
        body += hc; hdr = enc
    start = struct.pack('<QQI', len(body), len(hdr), zlib.crc32(hdr))
    blob = b'7z\xbc\xaf\x27\x1c\x00\x04' + struct.pack('<I', zlib.crc32(start)) + start + body + hdr
    if split:
        parts = [blob[i:i + split] for i in range(0, len(blob), split)]
        for i, p in enumerate(parts): open('%s.%03d' % (path, i + 1), 'wb').write(p)
    else:
        open(path, 'wb').write(blob)
