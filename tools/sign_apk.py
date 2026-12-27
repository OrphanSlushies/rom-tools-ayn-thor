#!/usr/bin/env python3
"""Signs an APK that build_android.sh's steps made without the release key, on the computer that has the key.
usage: sign_apk.py <unsigned.apk> <folder with release-key.pem and release-cert.pem> <out.apk>
Needs Python 3 and the cryptography package. Stops unless the certificate is the pinned release certificate."""
import hashlib, os, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mkapk
from cryptography.hazmat.primitives import serialization

src, keys, out = sys.argv[1:4]
for n in ("release-key.pem", "release-cert.pem"):
    if not os.path.isfile(os.path.join(keys, n)):
        sys.exit(n + " is missing")          # load_key would make a new key, which could never update the app
key, cert = mkapk.load_key(keys)
got = hashlib.sha256(cert.public_bytes(serialization.Encoding.DER)).hexdigest()
want = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "release-cert.sha256")).read().strip()
if got != want or key.public_key().public_numbers() != cert.public_key().public_numbers():
    sys.exit("not the release key: " + got)
data = open(src, "rb").read()
eocd = data[-22:]
assert eocd[:4] == b"PK\x05\x06", "not a plain unsigned APK"
size, off = struct.unpack("<II", eocd[12:20])
assert off + size + 22 == len(data), "already signed?"
open(out, "wb").write(mkapk.sign_v2(data[:off], data[off:off + size], eocd, key, cert))
print(out, hashlib.sha256(open(out, "rb").read()).hexdigest())
