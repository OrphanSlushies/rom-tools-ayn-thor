#!/bin/sh
# ROM Tools test gate. build_android.sh runs this first and stops if anything fails, so no APK is
# ever built from code that doesn't pass. Run it on its own with:  ./test.sh
#
# Builds the desktop test programs with AddressSanitizer and UndefinedBehaviorSanitizer (and
# warnings as errors), then test/run_tests.py runs every check: the archive unpackers against real
# RAR/7z files and unrar's output, the CHD reader against chdman's files, and the whole app on a mock
# Thor storage tree (sorting, the free-space check, the preview data, the move journal, undo, crash
# recovery, the saved archive-check cache, and every screen rendered once).
set -eu
cd "$(dirname "$0")"
T=build/test
mkdir -p "$T"
[ -f build/font_data.c ] || python3 tools/mkfont.py build/font_data.c
python3 tools/mkscript.py app/thor-backup.sh build/backup_sh.c
ROOT="$PWD/$T/rt"
HOSTCC=${HOSTCC:-cc}   # gcc or clang with the sanitizer runtimes
CF="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -DHOST -D_GNU_SOURCE -Wall -Wextra -Werror -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers -Wno-format-truncation -Wno-stringop-truncation -Iapp"
CORE="app/unarc.c app/un7z.c app/unrar.c app/chd.c"
echo "== building test programs (sanitizers on)"
"$HOSTCC" $CF "-DSTORAGE_ROOT=\"$ROOT/storage\"" app/gfx.c app/glass.c app/engine.c app/art.c app/backup.c app/ui.c app/romui.c $CORE build/font_data.c build/backup_sh.c test/host_main.c -o "$T/host" -lz -lpthread -lm
"$HOSTCC" $CF $CORE test/t_unarc.c -o "$T/t_unarc" -lz
"$HOSTCC" $CF $CORE test/t_chd.c -o "$T/t_chd" -lz
# the release code must also build cleanly for the Thor (warnings are errors here too)
. tools/toolchain.sh
AF="--target=aarch64-linux-android30 -O2 -fno-stack-protector -Wall -Werror -Wno-unused-parameter -Iapp"
HW="$AF -ffreestanding -fbuiltin -nostdlibinc -Iapp/shim"
for f in app/gfx.c app/engine.c app/art.c app/backup.c app/ui.c app/unarc.c app/un7z.c app/unrar.c app/chd.c app/glass.c app/android_main.c app/romui.c; do
  clang $HW -fsyntax-only "$f"
  [ -z "$NDK_SYSROOT" ] || clang $AF --sysroot="$NDK_SYSROOT" -DROMTOOLS_NDK -fsyntax-only "$f"
done
# the handwritten system declarations must match the official NDK headers exactly
if [ -n "$NDK_SYSROOT" ]; then
  clang $HW -S -emit-llvm test/abi_probe.c -o "$T/abi_hw.ll"
  clang $AF --sysroot="$NDK_SYSROOT" -DROMTOOLS_NDK -S -emit-llvm test/abi_probe.c -o "$T/abi_ndk.ll"
  python3 - "$T/abi_hw.ll" "$T/abi_ndk.ll" <<'PY'
import re, sys
def get(p, name):
    m = re.search(r"@%s = .*?\[\d+ x i64\] \[(.*?)\]" % name, open(p).read())
    return [int(x.split()[1]) for x in m.group(1).split(", ")]
hw, ndk = get(sys.argv[1], "romtools_abi_probe"), get(sys.argv[2], "romtools_abi_probe")
bad = [i for i, (a, b) in enumerate(zip(hw, ndk)) if a != b]
mn = get(sys.argv[1], "romtools_abi_min")[0] >= get(sys.argv[2], "romtools_abi_min")[0]
if bad or len(hw) != len(ndk) or not mn:
    sys.exit("ABI check FAILED: handwritten declarations differ from the NDK at probe entries %s (mutex ok: %s)" % (bad, mn))
print("== ABI check: %d sizes, offsets and constants match the official NDK headers" % len(hw))
PY
else
  echo "== ABI check skipped: the official NDK isn't in toolchain/ (see tools/get_toolchain.py)"
fi
ASAN_OPTIONS=detect_leaks=0:abort_on_error=1 UBSAN_OPTIONS=print_stacktrace=1 python3 test/run_tests.py "$T" "$ROOT"
# the compiled Java class belongs to its source (tools/mkdex.sh)
[ "$(sha256sum app/java/BackupJob.java | cut -c 1-64)" = "$(cat app/java/classes.dex.source)" ] || { echo "app/java/classes.dex is out of date: run tools/mkdex.sh"; exit 1; }
python3 test/test_backup.py /tmp/romtools-backup-test "${TOYBOX:-$(command -v toybox || echo none)}" "$PWD/$T/host"
