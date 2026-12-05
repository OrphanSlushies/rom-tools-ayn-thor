#!/usr/bin/env python3
"""Makes link-time stand-ins for Android's system libraries (libc, libm, libandroid, liblog, libz).

They only carry the right library names (sonames) and symbol names, so the linker can record
"this symbol comes from libandroid.so". On the device the real system libraries are used.
usage: mkstubs.py <outdir> <object files...>
"""
import os, subprocess, sys

ANDROID = ("ANativeWindow_", "ANativeActivity_", "ALooper_", "AInputQueue_", "AInputEvent_", "AKeyEvent_", "AMotionEvent_", "AConfiguration_")
LIBS = {"libandroid.so": [], "liblog.so": [], "libz.so": [], "libm.so": [], "libc.so": [], "libdl.so": []}
Z = {"inflate", "inflateEnd", "inflateInit2_", "crc32"}
M = {"expf", "sqrtf", "powf", "sinf", "cosf", "floorf", "ceilf", "logf"}


def main(out, objs):
    os.makedirs(out, exist_ok=True)
    defined, undefined = set(), set()
    for o in objs:
        for line in subprocess.check_output(["llvm-nm", o], text=True).splitlines():
            parts = line.split()
            if len(parts) == 2 and parts[0] == "U":
                undefined.add(parts[1])
            elif len(parts) == 3:
                defined.add(parts[2])
    for sym in sorted(undefined - defined):
        if sym.startswith(ANDROID):
            LIBS["libandroid.so"].append(sym)
        elif sym in ("dlsym", "dlopen", "dlclose", "dlerror"):
            LIBS["libdl.so"].append(sym)
        elif sym.startswith("__android_log"):
            LIBS["liblog.so"].append(sym)
        elif sym in Z:
            LIBS["libz.so"].append(sym)
        elif sym in M:
            LIBS["libm.so"].append(sym)
        else:
            LIBS["libc.so"].append(sym)
    for lib, syms in LIBS.items():
        src = os.path.join(out, lib + ".c")
        with open(src, "w") as f:
            for s in syms:
                f.write("void %s(void) {}\n" % s)
        obj = src + ".o"
        subprocess.check_call(["clang", "--target=aarch64-linux-android30", "-fPIC", "-ffreestanding", "-c", src, "-o", obj])
        subprocess.check_call(["ld.lld", "-shared", "--soname=" + lib, "-o", os.path.join(out, lib), obj])
        print(lib, len(syms))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2:])
