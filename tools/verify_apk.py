#!/usr/bin/env python3
"""Independent checks of a built APK: zip integrity, alignment, v2 signature, decoded manifest."""
import hashlib, struct, sys, zipfile
from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import padding


def u32(b, o): return struct.unpack_from("<I", b, o)[0]
def u16(b, o): return struct.unpack_from("<H", b, o)[0]


def lpseq(b):
    out, o = [], 0
    while o < len(b):
        n = u32(b, o); out.append(b[o + 4:o + 4 + n]); o += 4 + n
    assert o == len(b)
    return out


def check_zip(path, data):
    z = zipfile.ZipFile(path)
    assert z.testzip() is None, "CRC error"
    for i in z.infolist():
        lh = i.header_offset
        n, x = u16(data, lh + 26), u16(data, lh + 28)
        start = lh + 30 + n + x
        if i.compress_type == 0:
            al = 16384 if i.filename.endswith(".so") else 4
            assert start % al == 0, (i.filename, start)
        print("  %-32s %s %9d bytes, data at %d" % (i.filename, "stored " if i.compress_type == 0 else "deflate", i.file_size, start))
    return z


def check_v2(data):
    eocd = data.rfind(b"PK\x05\x06")
    cd_off = u32(data, eocd + 16)
    assert data[cd_off - 16:cd_off] == b"APK Sig Block 42"
    size = struct.unpack_from("<Q", data, cd_off - 24)[0]
    start = cd_off - size - 8
    assert struct.unpack_from("<Q", data, start)[0] == size
    o = start + 8
    v2 = None
    while o < cd_off - 24:
        ln = struct.unpack_from("<Q", data, o)[0]
        pid = u32(data, o + 8)
        if pid == 0x7109871A:
            v2 = data[o + 12:o + 8 + ln]
        o += 8 + ln
    assert v2, "no v2 block"
    signer = lpseq(lpseq(v2)[0])[0] if False else lpseq(v2[4:4 + u32(v2, 0)])[0]
    sd, sigs, pub = lpseq(signer)
    digests, certs, attrs = lpseq(sd)[:3]   # apksigner adds more fields after these
    alg, dig = lambda e: u32(e, 0), None
    d0 = lpseq(digests)[0]
    assert u32(d0, 0) == 0x0103
    want = lpseq(d0[4:])[0]
    # recompute over: entries, central directory, EOCD with CD offset = signing block offset
    e2 = bytearray(data[eocd:]); struct.pack_into("<I", e2, 16, start)
    chunks = []
    for part in (data[:start], data[cd_off:eocd], bytes(e2)):
        for i in range(0, len(part), 1 << 20):
            c = part[i:i + (1 << 20)]
            chunks.append(hashlib.sha256(b"\xa5" + struct.pack("<I", len(c)) + c).digest())
    got = hashlib.sha256(b"\x5a" + struct.pack("<I", len(chunks)) + b"".join(chunks)).digest()
    assert got == want, "digest mismatch"
    cert = x509.load_der_x509_certificate(lpseq(certs)[0])
    s0 = lpseq(sigs)[0]
    assert u32(s0, 0) == 0x0103
    sig = lpseq(s0[4:])[0]
    cert.public_key().verify(sig, sd, padding.PKCS1v15(), hashes.SHA256())
    assert cert.public_key().public_bytes(serialization.Encoding.DER, serialization.PublicFormat.SubjectPublicKeyInfo) == pub
    print("  v2 signature OK, signer:", cert.subject.rfc4514_string(), "sha256:", hashlib.sha256(cert.public_bytes(serialization.Encoding.DER)).hexdigest()[:16])


def strings(b, o):
    cnt, flags, sstart = u32(b, o + 8), u32(b, o + 16), u32(b, o + 20)
    utf8 = flags & 0x100   # aapt2 writes UTF-8 pools, tools/mkapk.py UTF-16
    out = []
    for i in range(cnt):
        so = o + sstart + u32(b, o + 28 + 4 * i)
        if utf8:
            so += 2 if b[so] & 0x80 else 1                       # length in characters
            n = ((b[so] & 0x7F) << 8 | b[so + 1]) if b[so] & 0x80 else b[so]
            so += 2 if b[so] & 0x80 else 1                       # length in bytes
            out.append(b[so:so + n].decode("utf-8"))
        else:
            n = u16(b, so)
            out.append(b[so + 2:so + 2 + 2 * n].decode("utf-16-le"))
    return out


def decode_axml(b):
    assert u16(b, 0) == 3 and u32(b, 4) == len(b)
    o = 8
    pool, rmap, depth, lines = None, [], 0, []
    while o < len(b):
        t, hs, sz = u16(b, o), u16(b, o + 2), u32(b, o + 4)
        if t == 1: pool = strings(b, o)
        elif t == 0x180: rmap = [u32(b, o + 8 + 4 * i) for i in range((sz - 8) // 4)]
        elif t == 0x102:
            name = pool[u32(b, o + 20)]
            n = u16(b, o + 28)
            attrs = []
            for i in range(n):
                a = o + 36 + 20 * i
                ns, nm, raw, vt, vd = u32(b, a), u32(b, a + 4), u32(b, a + 8), b[a + 15], u32(b, a + 16)
                rid = rmap[nm] if nm < len(rmap) else None
                v = pool[raw] if vt == 3 else ("@0x%08x" % vd if vt == 1 else ("true" if vd else "false") if vt == 0x12 else hex(vd) if vt == 0x11 else str(vd))
                attrs.append("%s%s=\"%s\"%s" % ("android:" if ns != 0xFFFFFFFF else "", pool[nm], v, "" if rid is None else "" ))
            lines.append("  " * depth + "<%s %s>" % (name, " ".join(attrs)))
            depth += 1
        elif t == 0x103: depth -= 1
        o += sz
    return "\n".join(lines)


def decode_arsc(b):
    assert u16(b, 0) == 2 and u32(b, 4) == len(b)
    vals = strings(b, 12)
    p = 12 + u32(b, 16)
    assert u16(b, p) == 0x200 and u32(b, p + 8) == 0x7F
    name = b[p + 12:p + 12 + 256].decode("utf-16-le").rstrip("\0")
    types = strings(b, p + u32(b, p + 268)); keys = strings(b, p + u32(b, p + 276))
    print("  arsc: package", name, "types", types, "keys", keys, "values", vals)


if __name__ == "__main__":
    path = sys.argv[1]
    data = open(path, "rb").read()
    z = check_zip(path, data)
    check_v2(data)
    decode_arsc(z.read("resources.arsc"))
    print(decode_axml(z.read("AndroidManifest.xml")))
    if "res/drawable/icon.xml" in z.namelist(): print(decode_axml(z.read("res/drawable/icon.xml")))
