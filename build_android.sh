#!/bin/sh
# Builds ROM Tools for Android (arm64): build/rom-tools-android-v<version>.apk. Pure C, one native
# library and one small Java class (tools/mkdex.sh).
#
# 1. The test gate (./test.sh) runs first; nothing is built if any check fails.
# 2. With Google's official toolchain in toolchain/ (unpack the downloads with tools/get_toolchain.py)
#    it is used: the NDK's sysroot for the headers and system libraries, aapt2 + android.jar (API 33) for
#    the manifest and icon, zipalign and apksigner. Anything missing falls back to the built-in
#    equivalents (handwritten declarations, tools/mkstubs.py, tools/mkapk.py's writer and signer).
# 3. Signed with keys/release-key.pem; the build fails unless the signer is the pinned release
#    certificate (tools/release-cert.sha256), so every APK can update the installed app.
set -e
cd "$(dirname "$0")"
VERSION=1.11.1
CODE=35
. tools/toolchain.sh
toolchain_report
[ -f keys/release-key.pem ] || { echo "keys/release-key.pem is missing: the APK must be signed with the release key"; exit 1; }

./test.sh

echo "== building the native library"
mkdir -p build/obj
rm -f build/obj/*.o
[ -f build/font_data.c ] || python3 tools/mkfont.py build/font_data.c
python3 tools/mkscript.py app/thor-backup.sh build/backup_sh.c
CF="--target=aarch64-linux-android30 -O2 -g -fno-omit-frame-pointer -fPIC -fno-stack-protector -mno-outline-atomics -fno-math-errno -fvisibility=hidden -ffunction-sections -fdata-sections -Wall -Werror -Wno-unused-parameter -Iapp"
if [ -n "$NDK_SYSROOT" ]; then
  CF="$CF --sysroot=$NDK_SYSROOT -DROMTOOLS_NDK"
else
  CF="$CF -ffreestanding -fbuiltin -nostdlibinc -Iapp/shim"
fi
for f in app/gfx.c app/engine.c app/art.c app/backup.c app/ui.c app/unarc.c app/un7z.c app/unrar.c app/chd.c app/glass.c app/android_main.c app/romui.c build/font_data.c build/backup_sh.c; do
  clang $CF -c "$f" -o "build/obj/$(basename "$f" .c).o"
done
if [ -n "$NDK_SYSROOT" ]; then
  LIBDIR="$NDK_SYSROOT/usr/lib/aarch64-linux-android/30"     # the NDK's stub libraries for Android 11 (minSdk 30)
else
  python3 tools/mkstubs.py build/stubs build/obj/*.o > /dev/null
  LIBDIR=build/stubs
fi
ld.lld -shared --soname=libromtools.so -o build/libromtools.so build/obj/*.o -L"$LIBDIR" \
  --as-needed -landroid -llog -lz -lm -ldl -lc --no-undefined --hash-style=both \
  -z max-page-size=16384 -z now -z relro -z noexecstack --gc-sections --build-id -O2
cp build/libromtools.so "build/libromtools-symbols-v$VERSION.so"   # for reading crash reports
llvm-strip --strip-unneeded build/libromtools.so
python3 tools/mkicon.py build/icon

OUT="build/rom-tools-android-v$VERSION.apk"
echo "== packaging $OUT"
if [ -n "$BUILD_TOOLS" ] && [ -n "$ANDROID_JAR" ]; then
  rm -rf build/aapt && mkdir -p build/aapt
  python3 tools/mkapk.py --res build/aapt build/icon
  "$BUILD_TOOLS/aapt2" compile --dir build/aapt/res -o build/aapt/res.zip
  "$BUILD_TOOLS/aapt2" link -o build/aapt/base.apk -I "$ANDROID_JAR" --manifest build/aapt/AndroidManifest.xml \
    --min-sdk-version 30 --target-sdk-version 33 --version-code "$CODE" --version-name "$VERSION" build/aapt/res.zip
  python3 tools/mkapk.py --assemble build/aapt/base.apk build/libromtools.so build/aapt/unsigned.apk
  # 16 KB page alignment for the library (-P 16 is in build-tools 35 and later; older ones check 4 KB)
  "$BUILD_TOOLS/zipalign" -c -P 16 4 build/aapt/unsigned.apk 2>/dev/null || "$BUILD_TOOLS/zipalign" -c -p 4 build/aapt/unsigned.apk
  # apksigner takes the key as PKCS#8 DER: made here, used once, removed
  python3 -c "import sys; from cryptography.hazmat.primitives import serialization as s
k = s.load_pem_private_key(open('keys/release-key.pem','rb').read(), None)
open('build/aapt/key.pk8','wb').write(k.private_bytes(s.Encoding.DER, s.PrivateFormat.PKCS8, s.NoEncryption()))"
  apksigner_cmd sign --key build/aapt/key.pk8 --cert keys/release-cert.pem --min-sdk-version 30 \
    --alignment-preserved true --v1-signing-enabled false --v2-signing-enabled true --v3-signing-enabled true --out "$OUT" build/aapt/unsigned.apk || { rm -f build/aapt/key.pk8; exit 1; }
  rm -f build/aapt/key.pk8
else
  python3 tools/mkapk.py build/libromtools.so build/icon "$OUT" $VERSION $CODE
fi

echo "== checking $OUT"
python3 tools/verify_apk.py "$OUT" > build/verify.txt
grep -q "v2 signature OK" build/verify.txt
# the official tools check it too: Google's (toolchain/) when present, else AOSP's builds if installed
ZA="${BUILD_TOOLS:+$BUILD_TOOLS/zipalign}"; ZA="${ZA:-$(command -v zipalign || true)}"
if [ -n "$ZA" ]; then { "$ZA" -c -P 16 4 "$OUT" 2>/dev/null || "$ZA" -c -p 4 "$OUT"; } && echo "  zipalign: aligned ($ZA)"; fi
if [ -n "$BUILD_TOOLS" ]; then SIGNER=apksigner_cmd; elif command -v apksigner > /dev/null; then SIGNER=apksigner; else SIGNER=""; fi
if [ -n "$SIGNER" ]; then
  $SIGNER verify --min-sdk-version 30 --print-certs "$OUT" > build/apksigner.txt
  GOT=$(grep -i "certificate SHA-256 digest" build/apksigner.txt | head -1 | awk '{print $NF}')
  echo "  apksigner: verified ($SIGNER)"
else
  GOT=$(python3 -c "import zipfile,sys" && sed -n 's/.*sha256: \([0-9a-f]*\).*/\1/p' build/verify.txt)
fi
WANT=$(cat tools/release-cert.sha256)
case "$WANT" in "$GOT"*) echo "  signed with the release key ($WANT)";; *) echo "  WRONG SIGNER: $GOT (expected $WANT)"; exit 1;; esac
ls -l "$OUT"
