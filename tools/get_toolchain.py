#!/usr/bin/env python3
"""Unpacks Google's official Android downloads into toolchain/, where build_android.sh finds them.

usage: get_toolchain.py <file.zip> [<file.zip> ...]

Takes any of (from https://dl.google.com/android/repository/):
  build-tools_r33.x.x-linux.zip (or newer)  -> toolchain/build-tools/<version>/  (aapt2, zipalign, apksigner)
  platform-33*.zip                           -> toolchain/platforms/android-33/   (android.jar)
  android-ndk-r*-linux.zip, or a zip of just its sysroot folder -> toolchain/sysroot/
Only what the build uses is unpacked (from the NDK: the headers and the 64-bit ARM libraries).
Each zip's SHA-256 and Pkg.Revision are written to toolchain/SOURCES.txt, which the build prints."""
import hashlib, os, re, shutil, stat, sys, zipfile

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TC = os.path.join(HERE, "toolchain")


def safe(name):
    return not (name.startswith("/") or "\\" in name or any(p == ".." for p in name.split("/")))


def extract(z, info, dest):
    if not safe(info.filename):
        sys.exit("refusing an unsafe path in the zip: " + info.filename)
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    mode = (info.external_attr >> 16) & 0o777
    if stat.S_ISLNK(info.external_attr >> 16):
        return   # links aren't needed by the build
    with z.open(info) as src, open(dest, "wb") as out:
        shutil.copyfileobj(src, out)
    if mode & 0o111:
        os.chmod(dest, 0o755)


def props(z, names, suffix):
    for n in names:
        if n.endswith(suffix):
            return dict(re.findall(r"^([\w.]+)\s*=\s*(.*?)\s*$", z.read(n).decode("utf-8", "replace"), re.M))
    return {}


def main(paths):
    os.makedirs(TC, exist_ok=True)
    log = []
    for path in paths:
        h = hashlib.sha256(open(path, "rb").read()).hexdigest()
        z = zipfile.ZipFile(path)
        names = z.namelist()
        infos = z.infolist()
        kind = None
        if any(n.endswith("/aapt2") for n in names) and any(n.endswith("/zipalign") for n in names):
            kind = "build-tools"
            top = [n for n in names if n.endswith("/aapt2")][0].rsplit("/", 1)[0]
            ver = props(z, names, top + "/source.properties").get("Pkg.Revision", os.path.basename(top))
            dest = os.path.join(TC, "build-tools", ver)
            shutil.rmtree(dest, ignore_errors=True)
            for i in infos:
                if i.filename.startswith(top + "/") and not i.is_dir():
                    extract(z, i, os.path.join(dest, i.filename[len(top) + 1:]))
        elif any(n.endswith("/android.jar") for n in names) and not any("sysroot/" in n for n in names):
            kind = "platform"
            jar = [n for n in names if n.endswith("/android.jar")][0]
            top = jar.rsplit("/", 1)[0]
            p = props(z, names, top + "/source.properties")
            api = p.get("AndroidVersion.ApiLevel", "")
            if api and api != "33":
                sys.exit("%s is the platform for API %s; the build needs API 33" % (os.path.basename(path), api))
            ver = p.get("Pkg.Revision", "?")
            dest = os.path.join(TC, "platforms", "android-33")
            shutil.rmtree(dest, ignore_errors=True)
            for i in infos:
                if i.filename.startswith(top + "/") and not i.is_dir() and i.filename.count("/") == top.count("/") + 1:
                    extract(z, i, os.path.join(dest, i.filename[len(top) + 1:]))
        else:
            hdr = [n for n in names if n.endswith("sysroot/usr/include/android/native_activity.h")]
            if hdr:
                kind = "ndk"
                root = hdr[0][:-len("usr/include/android/native_activity.h")]
                ver = props(z, names, "source.properties").get("Pkg.Revision", "?")
                dest = os.path.join(TC, "sysroot")
                shutil.rmtree(dest, ignore_errors=True)
                for i in infos:
                    n = i.filename
                    if not n.startswith(root) or i.is_dir():
                        continue
                    rel = n[len(root):]
                    if rel.startswith("usr/include/") or rel.startswith("usr/lib/aarch64-linux-android/"):
                        extract(z, i, os.path.join(dest, rel))
        if not kind:
            sys.exit("%s isn't a build-tools, platform or NDK zip" % path)
        log.append("%-12s %-10s %s  sha256 %s" % (kind, ver, os.path.basename(path), h))
        print("unpacked", log[-1])
    with open(os.path.join(TC, "SOURCES.txt"), "a") as f:
        f.write("".join(l + "\n" for l in log))


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    main(sys.argv[1:])
