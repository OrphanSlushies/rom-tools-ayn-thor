#!/usr/bin/env python3
"""Builds and signs the APK without the Android SDK.

Writes the binary AndroidManifest.xml and resources.arsc (for the icon), lays out the zip with the
alignment Android expects (resources.arsc on 4 bytes, the native library on 16 KB), and signs it with
APK Signature Scheme v2 using a key kept in keys/ (the same key must sign every update).
usage: mkapk.py <libromtools.so> <icon dir (icon_bg.png, icon_fg.png)> <out.apk> <version-name> <version-code>

With Google's build-tools (build_android.sh decides) the manifest and icon are made by aapt2 instead:
       mkapk.py --res <out dir> <icon dir>                      writes AndroidManifest.xml + res/ for aapt2
       mkapk.py --assemble <aapt2 base.apk> <libromtools.so> <out.apk>
                                                                adds the library (16 KB aligned), unsigned:
                                                                apksigner signs it with the same key
"""
import hashlib, os, struct, sys, zlib, datetime
from cryptography import x509
from cryptography.x509.oid import NameOID
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import rsa, padding

PKG = "com.romtools.thor"
ANDROID_NS = "http://schemas.android.com/apk/res/android"
ATTR = {  # framework attribute resource ids
    "theme": 0x01010000, "label": 0x01010001, "icon": 0x01010002, "name": 0x01010003, "permission": 0x01010006,
    "hasCode": 0x0101000C, "exported": 0x01010010, "launchMode": 0x0101001D,
    "configChanges": 0x0101001F, "value": 0x01010024, "minSdkVersion": 0x0101020C,
    "versionCode": 0x0101021B, "versionName": 0x0101021C, "targetSdkVersion": 0x01010270,
    "drawable": 0x01010199,
}
T_REF, T_STR, T_DEC, T_HEX, T_BOOL = 0x01, 0x03, 0x10, 0x11, 0x12
THEME_BLACK_NOTITLE_FULLSCREEN = 0x0103000A
ICON_ID = 0x7F010000          # drawable/icon (adaptive icon XML)
ICON_BG_ID = 0x7F010001       # drawable/icon_bg
ICON_FG_ID = 0x7F010002       # drawable/icon_fg


# ------------------------------------------------------------------ string pool (UTF-16)
def string_pool(strings):
    offs, data = [], bytearray()
    for s in strings:
        offs.append(len(data))
        u = s.encode("utf-16-le")
        n = len(u) // 2
        assert n < 0x8000
        data += struct.pack("<H", n) + u + b"\0\0"
    while len(data) % 4:
        data += b"\0"
    hdr = 28
    start = hdr + 4 * len(strings)
    body = b"".join(struct.pack("<I", o) for o in offs) + bytes(data)
    return struct.pack("<HHIIIIII", 0x0001, hdr, hdr + len(body), len(strings), 0, 0, start, 0) + body


# ------------------------------------------------------------------ binary XML
class Xml:
    def __init__(self):
        self.ids, self.plain = [], []   # attribute names with resource ids come first in the pool

    def idx(self, s):
        if s in self.ids:
            return self.ids.index(s)
        if s not in self.plain:
            self.plain.append(s)
        return len(ATTR_ORDER) + self.plain.index(s)


ATTR_ORDER = []


def manifest(version_name, version_code):
    # (tag, [(ns?, name, type, value)], children)
    A = lambda n, t, v: (True, n, t, v)
    P = lambda n, t, v: (False, n, t, v)
    tree = ("manifest", [P("package", T_STR, PKG), A("versionCode", T_DEC, version_code), A("versionName", T_STR, version_name)], [
        ("uses-sdk", [A("minSdkVersion", T_DEC, 30), A("targetSdkVersion", T_DEC, 33)], []),
        ("uses-permission", [A("name", T_STR, "android.permission.MANAGE_EXTERNAL_STORAGE")], []),
        ("uses-permission", [A("name", T_STR, "android.permission.READ_EXTERNAL_STORAGE")], []),
        ("uses-permission", [A("name", T_STR, "android.permission.WRITE_EXTERNAL_STORAGE")], []),
        ("uses-permission", [A("name", T_STR, "android.permission.INTERNET")], []),   # box art (LaunchBox Games Database)
        ("uses-permission", [A("name", T_STR, "android.permission.RECEIVE_BOOT_COMPLETED")], []),   # the backup schedule survives a restart
        ("uses-permission", [A("name", T_STR, "android.permission.QUERY_ALL_PACKAGES")], []),       # names of the apps to back up
        ("application", [A("theme", T_REF, THEME_BLACK_NOTITLE_FULLSCREEN), A("label", T_STR, "ROM Tools"),
                         A("icon", T_REF, ICON_ID), A("hasCode", T_BOOL, True)], [
            ("activity", [A("theme", T_REF, THEME_BLACK_NOTITLE_FULLSCREEN), A("label", T_STR, "ROM Tools"),
                          A("name", T_STR, "android.app.NativeActivity"), A("exported", T_BOOL, True),
                          A("launchMode", T_DEC, 0), A("configChanges", T_HEX, 0x40003FF0)], [
                ("meta-data", [A("name", T_STR, "android.app.lib_name"), A("value", T_STR, "romtools")], []),
                ("intent-filter", [], [
                    ("action", [A("name", T_STR, "android.intent.action.MAIN")], []),
                    ("category", [A("name", T_STR, "android.intent.category.LAUNCHER")], []),
                ]),
            ]),
            ("service", [A("name", T_STR, PKG + ".BackupJob"), A("permission", T_STR, "android.permission.BIND_JOB_SERVICE"), A("exported", T_BOOL, True)], []),
        ]),
    ])
    return axml(tree)


def adaptive_icon():
    A = lambda n, t, v: (True, n, t, v)
    return axml(("adaptive-icon", [], [
        ("background", [A("drawable", T_REF, ICON_BG_ID)], []),
        ("foreground", [A("drawable", T_REF, ICON_FG_ID)], []),
    ]))


def axml(tree):
    # collect strings: resource-id attribute names first, in a fixed order
    used = []
    def walk(n):
        for a in n[1]:
            if a[0] and a[1] not in used:
                used.append(a[1])
        for c in n[2]:
            walk(c)
    walk(tree)
    used.sort(key=lambda n: ATTR[n])
    pool = list(used)
    def S(s):
        if s not in pool:
            pool.append(s)
        return pool.index(s)
    S("android"); S(ANDROID_NS)
    nodes = []
    def node(kind, ext):
        return struct.pack("<HHIII", kind, 16, 16 + len(ext), 1, 0xFFFFFFFF) + ext
    nodes.append(node(0x0100, struct.pack("<II", S("android"), S(ANDROID_NS))))
    def emit(n):
        tag, attrs, kids = n
        attrs = sorted(attrs, key=lambda a: (ATTR[a[1]] if a[0] else -1))
        body = b""
        for isns, name, t, v in attrs:
            ns = S(ANDROID_NS) if isns else 0xFFFFFFFF
            ni = S(name)
            if t == T_STR:
                raw = S(v); data = raw
            elif t == T_BOOL:
                raw = 0xFFFFFFFF; data = 0xFFFFFFFF if v else 0
            else:
                raw = 0xFFFFFFFF; data = v
            body += struct.pack("<IIIHBBI", ns, ni, raw, 8, 0, t, data)
        ext = struct.pack("<IIHHHHHH", 0xFFFFFFFF, S(tag), 20, 20, len(attrs), 0, 0, 0) + body
        nodes.append(node(0x0102, ext))
        for k in kids:
            emit(k)
        nodes.append(node(0x0103, struct.pack("<II", 0xFFFFFFFF, S(tag))))
    emit(tree)
    nodes.append(node(0x0101, struct.pack("<II", S("android"), S(ANDROID_NS))))
    sp = string_pool(pool)
    rmap = b"".join(struct.pack("<I", ATTR[n]) for n in used)
    rm = struct.pack("<HHI", 0x0180, 8, 8 + len(rmap)) + rmap
    body = sp + rm + b"".join(nodes)
    return struct.pack("<HHI", 0x0003, 8, 8 + len(body)) + body


# ------------------------------------------------------------------ resources.arsc (one drawable)
def resources():
    """drawable/icon -> res/drawable/icon.xml (adaptive), icon_bg / icon_fg -> PNG layers"""
    paths = ["res/drawable/icon.xml", "res/drawable/icon_bg.png", "res/drawable/icon_fg.png"]
    values = string_pool(paths)
    type_strings = string_pool(["drawable"])
    key_strings = string_pool(["icon", "icon_bg", "icon_fg"])
    n = len(paths)
    spec = struct.pack("<HHIBBHI", 0x0202, 16, 16 + 4 * n, 1, 0, 0, n) + b"\0" * (4 * n)
    config = struct.pack("<I", 64) + b"\0" * 60
    entries = b"".join(struct.pack("<HHI", 8, 0, i) + struct.pack("<HBBI", 8, 0, T_STR, i) for i in range(n))
    hdr_size = 20 + len(config)
    offsets = b"".join(struct.pack("<I", 16 * i) for i in range(n))
    entries_start = hdr_size + len(offsets)
    tsize = entries_start + len(entries)
    typ = struct.pack("<HHIBBHII", 0x0201, hdr_size, tsize, 1, 0, 0, n, entries_start) + config + offsets + entries
    name = PKG.encode("utf-16-le").ljust(256, b"\0")
    pkg_hdr = 288
    type_off = pkg_hdr
    key_off = type_off + len(type_strings)
    pkg_body = type_strings + key_strings + spec + typ
    pkg = struct.pack("<HHII", 0x0200, pkg_hdr, pkg_hdr + len(pkg_body), 0x7F) + name + \
        struct.pack("<IIIII", type_off, 1, key_off, 3, 0) + pkg_body
    assert len(pkg) == pkg_hdr + len(pkg_body)
    body = values + pkg
    return struct.pack("<HHII", 0x0002, 12, 12 + len(body), 1) + body


# ------------------------------------------------------------------ zip
def dos_time():
    return (0 << 11) | (0 << 5), ((2026 - 1980) << 9) | (11 << 5) | 25


def build_zip(entries):
    """entries: (name, data, compress, align). Returns (bytes, cd_offset)."""
    out = bytearray()
    cd = bytearray()
    t, d = dos_time()
    for name, data, compress, align in entries:
        nb = name.encode()
        crc = zlib.crc32(data) & 0xFFFFFFFF
        if compress:
            co = zlib.compressobj(9, zlib.DEFLATED, -15)
            comp = co.compress(data) + co.flush()
            method = 8
        else:
            comp, method = data, 0
        off = len(out)
        extra = b""
        if align and not compress:
            pos = off + 30 + len(nb)
            pad = (-pos) % align
            if pad:
                if pad < 4:
                    pad += align
                extra = struct.pack("<HH", 0xD935, pad - 4) + b"\0" * (pad - 4)   # same extra id zipalign uses
        out += struct.pack("<IHHHHHIIIHH", 0x04034B50, 20, 0, method, t, d, crc, len(comp), len(data), len(nb), len(extra)) + nb + extra
        if align and not compress:
            assert len(out) % align == 0, name
        out += comp
        cd += struct.pack("<IHHHHHHIIIHHHHHII", 0x02014B50, 20, 20, 0, method, t, d, crc, len(comp), len(data), len(nb), 0, 0, 0, 0, 0, off) + nb
    cd_off = len(out)
    eocd = struct.pack("<IHHHHIIH", 0x06054B50, 0, 0, len(entries), len(entries), len(cd), cd_off, 0)
    return bytes(out), bytes(cd), eocd, cd_off


# ------------------------------------------------------------------ APK Signature Scheme v2
def lp(b):
    return struct.pack("<I", len(b)) + b


def chunk_digest(parts):
    digests = []
    for p in parts:
        for i in range(0, len(p), 1 << 20):
            c = p[i:i + (1 << 20)]
            digests.append(hashlib.sha256(b"\xa5" + struct.pack("<I", len(c)) + c).digest())
    return hashlib.sha256(b"\x5a" + struct.pack("<I", len(digests)) + b"".join(digests)).digest()


def load_key(keydir):
    os.makedirs(keydir, exist_ok=True)
    kp, cp = os.path.join(keydir, "release-key.pem"), os.path.join(keydir, "release-cert.pem")
    if not os.path.exists(kp):
        key = rsa.generate_private_key(public_exponent=65537, key_size=2048)
        nm = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, "ROM Tools for AYN Thor")])
        now = datetime.datetime(2026, 11, 25, tzinfo=datetime.timezone.utc)
        cert = (x509.CertificateBuilder().subject_name(nm).issuer_name(nm).public_key(key.public_key())
                .serial_number(x509.random_serial_number()).not_valid_before(now)
                .not_valid_after(now + datetime.timedelta(days=365 * 30)).sign(key, hashes.SHA256()))
        open(kp, "wb").write(key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
        open(cp, "wb").write(cert.public_bytes(serialization.Encoding.PEM))
    key = serialization.load_pem_private_key(open(kp, "rb").read(), None)
    cert = x509.load_pem_x509_certificate(open(cp, "rb").read())
    return key, cert


def sign_v2(body, cd, eocd, key, cert):
    digest = chunk_digest([body, cd, eocd])   # eocd's CD offset already equals the signing block offset
    alg = 0x0103   # RSASSA-PKCS1-v1_5 with SHA2-256
    cert_der = cert.public_bytes(serialization.Encoding.DER)
    signed_data = lp(lp(struct.pack("<I", alg) + lp(digest))) + lp(lp(cert_der)) + lp(b"")
    sig = key.sign(signed_data, padding.PKCS1v15(), hashes.SHA256())
    pub = key.public_key().public_bytes(serialization.Encoding.DER, serialization.PublicFormat.SubjectPublicKeyInfo)
    signer = lp(signed_data) + lp(lp(struct.pack("<I", alg) + lp(sig))) + lp(pub)
    value = lp(lp(signer))
    pair = struct.pack("<Q", 4 + len(value)) + struct.pack("<I", 0x7109871A) + value
    size = len(pair) + 8 + 16
    block = struct.pack("<Q", size) + pair + struct.pack("<Q", size) + b"APK Sig Block 42"
    new_eocd = eocd[:16] + struct.pack("<I", len(body) + len(block)) + eocd[20:]
    return body + block + cd + new_eocd


def dex():
    """the compiled app/java/BackupJob.java (tools/mkdex.sh)"""
    return open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "app", "java", "classes.dex"), "rb").read()


def main(so, icondir, out, vname, vcode):
    entries = [
        ("AndroidManifest.xml", manifest(vname, int(vcode)), True, 0),
        ("resources.arsc", resources(), False, 4),
        ("res/drawable/icon.xml", adaptive_icon(), True, 0),
        ("res/drawable/icon_bg.png", open(os.path.join(icondir, "icon_bg.png"), "rb").read(), False, 4),
        ("res/drawable/icon_fg.png", open(os.path.join(icondir, "icon_fg.png"), "rb").read(), False, 4),
        ("classes.dex", dex(), True, 0),
        ("lib/arm64-v8a/libromtools.so", open(so, "rb").read(), False, 16384),
    ]
    body, cd, eocd, cd_off = build_zip(entries)
    key, cert = load_key(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "keys"))
    apk = sign_v2(body, cd, eocd, key, cert)
    open(out, "wb").write(apk)
    print(out, len(apk), "bytes")


# ------------------------------------------------------------------ for aapt2 (official build-tools)
MANIFEST_XML = """<?xml version="1.0" encoding="utf-8"?>
<!-- the same manifest tools/mkapk.py writes in binary form without the build-tools -->
<manifest xmlns:android="http://schemas.android.com/apk/res/android" package="%s">
    <uses-permission android:name="android.permission.MANAGE_EXTERNAL_STORAGE" />
    <uses-permission android:name="android.permission.READ_EXTERNAL_STORAGE" />
    <uses-permission android:name="android.permission.WRITE_EXTERNAL_STORAGE" />
    <uses-permission android:name="android.permission.INTERNET" />
    <uses-permission android:name="android.permission.RECEIVE_BOOT_COMPLETED" />
    <uses-permission android:name="android.permission.QUERY_ALL_PACKAGES" />
    <application android:theme="@android:style/Theme.Black.NoTitleBar.Fullscreen" android:label="ROM Tools"
                 android:icon="@drawable/icon" android:hasCode="true">
        <activity android:name="android.app.NativeActivity" android:theme="@android:style/Theme.Black.NoTitleBar.Fullscreen"
                  android:label="ROM Tools" android:exported="true" android:launchMode="standard"
                  android:configChanges="keyboard|keyboardHidden|navigation|orientation|screenLayout|uiMode|screenSize|smallestScreenSize|density|layoutDirection|fontScale">
            <meta-data android:name="android.app.lib_name" android:value="romtools" />
            <intent-filter>
                <action android:name="android.intent.action.MAIN" />
                <category android:name="android.intent.category.LAUNCHER" />
            </intent-filter>
        </activity>
        <service android:name=".BackupJob" android:permission="android.permission.BIND_JOB_SERVICE" android:exported="true" />
    </application>
</manifest>
"""
ICON_XML = """<?xml version="1.0" encoding="utf-8"?>
<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">
    <background android:drawable="@drawable/icon_bg" />
    <foreground android:drawable="@drawable/icon_fg" />
</adaptive-icon>
"""


def write_res(out, icondir):
    d = os.path.join(out, "res", "drawable")
    os.makedirs(d, exist_ok=True)
    open(os.path.join(out, "AndroidManifest.xml"), "w").write(MANIFEST_XML % PKG)
    open(os.path.join(d, "icon.xml"), "w").write(ICON_XML)
    for f in ("icon_bg.png", "icon_fg.png"):
        open(os.path.join(d, f), "wb").write(open(os.path.join(icondir, f), "rb").read())


def assemble(base, so, out):
    """aapt2's APK plus the library, laid out like the built-in build: stored entries 4-byte aligned,
    the library stored and 16 KB aligned (so Android can map it in place on 16 KB page devices too)"""
    import zipfile
    z = zipfile.ZipFile(base)
    entries = []
    for i in z.infolist():
        if i.filename.startswith("lib/") or i.filename.startswith("META-INF/"):
            continue
        stored = i.compress_type == zipfile.ZIP_STORED
        entries.append((i.filename, z.read(i), not stored, 4 if stored else 0))
    entries.append(("classes.dex", dex(), True, 0))
    entries.append(("lib/arm64-v8a/libromtools.so", open(so, "rb").read(), False, 16384))
    body, cd, eocd, _ = build_zip(entries)
    open(out, "wb").write(body + cd + eocd)
    print(out, "(unsigned)", len(body + cd + eocd), "bytes")


if __name__ == "__main__":
    if sys.argv[1] == "--res":
        write_res(sys.argv[2], sys.argv[3])
    elif sys.argv[1] == "--assemble":
        assemble(sys.argv[2], sys.argv[3], sys.argv[4])
    else:
        main(*sys.argv[1:6])
