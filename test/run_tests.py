#!/usr/bin/env python3
"""The checks behind ./test.sh. usage: run_tests.py <build/test dir> <mock storage root>

Every check prints PASS or FAIL; any FAIL makes the script (and so the build) fail."""
import hashlib, json, os, shutil, subprocess, sys, zipfile

T, ROOT = sys.argv[1], sys.argv[2]
HERE = os.path.dirname(os.path.abspath(__file__))
REAL = os.path.join(HERE, "fixtures", "real")
R4 = os.path.join(HERE, "fixtures", "rar4")
HOST, UNARC, TCHD = os.path.join(T, "host"), os.path.join(T, "t_unarc"), os.path.join(T, "t_chd")
EXP = json.load(open(os.path.join(REAL, "expected.json")))
SD_ID = "1234-ABCD"
failures = []


def check(name, ok, detail=""):
    print("  %-62s %s%s" % (name, "PASS" if ok else "FAIL", ("  (" + detail + ")") if detail and not ok else ""))
    if not ok:
        failures.append(name)


def sha(p):
    return hashlib.sha256(open(p, "rb").read()).hexdigest()


def tree(base, skip=()):
    """{relative path: sha256} of the regular files under base"""
    out = {}
    if not os.path.isdir(base):
        return out
    for dp, dn, fn in os.walk(base):
        for f in fn:
            p = os.path.join(dp, f)
            rel = os.path.relpath(p, base)
            if rel in skip:
                continue
            out[rel] = sha(p)
    return out


def run(*a, env=None, timeout=300):
    e = dict(os.environ)
    if env:
        e.update(env)
    return subprocess.run(a, capture_output=True, text=True, env=e, timeout=timeout)


# ---------------------------------------------------------------- 1. archives
def unpack(name, vols, outdir):
    shutil.rmtree(outdir, ignore_errors=True)
    os.makedirs(outdir)
    return run(UNARC, "x", outdir, *vols)


print("== archives made by the real tools (rar 7, 7-Zip)")
dl = os.path.join(REAL, "Download")
for name, e in sorted(EXP.items()):
    if not name.endswith((".rar", ".7z", ".001")):
        continue
    stem = name.split(".part")[0] if ".part" in name else name.rsplit(".", 1)[0]
    if name.endswith(".001"):
        stem = name[:-len(".7z.001")]
        vols = sorted(f for f in os.listdir(dl) if f.startswith(stem + ".7z."))
    elif ".part" in name:
        vols = sorted(f for f in os.listdir(dl) if f.startswith(stem + ".part"))
    else:
        vols = [name]
    out = os.path.join(T, "x_" + stem)
    r = unpack(name, [os.path.join(dl, v) for v in vols], out)
    if e["sys"] is None:   # the password-protected one
        check("%s refused cleanly" % name, r.returncode != 0 and "password" in r.stdout.lower(), r.stdout.strip()[-120:])
        continue
    got = {os.path.basename(k): v for k, v in tree(out).items()}
    ok = r.returncode == 0 and all(got.get(k) == v for k, v in e["files"].items())
    check("%s (%d part%s) unpacks byte-exact" % (name, len(vols), "" if len(vols) == 1 else "s"), ok, r.stdout.strip()[-160:])

print("== RAR 2.x/4 archives made by WinRAR (libarchive's test set), against unrar")
r4exp = json.load(open(os.path.join(R4, "expected.json")))
for name, e in sorted(r4exp.items()):
    out = os.path.join(T, "r4_" + name)
    r = unpack(name, [os.path.join(R4, v) for v in e["vols"]], out)
    got = tree(out)
    if r.returncode == 0:
        check("%s matches unrar" % name, got == e["files"], "%d vs %d files" % (len(got), len(e["files"])))
    else:
        # RAR's PPMd ("text") mode is documented as unsupported: it must be refused with that reason, and
        # the file it stopped in must not be left half-written
        msg = r.stdout.strip().splitlines()[-1] if r.stdout.strip() else ""
        bad = [k for k, v in got.items() if e["files"].get(k) != v]
        check("%s refused cleanly (PPMd text mode)" % name, "ppmd" in msg.lower() and not bad, msg[-160:] + (" partial: %s" % bad if bad else ""))

print("== synthetic archive tests (edge cases the real tools can't make: RAR4 .r00 sets, filters, encodings)")
for gen, chk in (("gen7z.py", "check.py"), ("genrar.py", "checkrar.py")):
    d = os.path.join(T, gen[:-3])
    shutil.rmtree(d, ignore_errors=True)
    g = run(sys.executable, os.path.join(HERE, gen), d)
    c = run(sys.executable, os.path.join(HERE, chk), d, UNARC) if g.returncode == 0 else g
    check("%s + %s" % (gen, chk), c.returncode == 0 and "SOME FAILED" not in c.stdout and "FAIL" not in c.stdout.replace("FAILED", ""), (c.stdout + c.stderr)[-300:])

# ---------------------------------------------------------------- 2. CHD
print("== CHD files made by chdman")
want_kind = {"Alpha.chd": "cd", "Bravo.chd": "cd", "Charlie.chd": "cd", "Delta.chd": "cd", "Echo.chd": "cd", "Foxtrot.chd": "cd",
             "Golf.chd": "gd", "Hotel.chd": "dvd", "India.chd": "dvd", "Juliett.chd": "cd", "Kilo.chd": "cd"}
for f, k in sorted(want_kind.items()):
    out = os.path.join(T, f + ".head")
    r = run(TCHD, os.path.join(dl, f), out)
    check("%s is read as %s" % (f, k.upper()), ("kind=%s " % k) in r.stdout, r.stdout.strip())
for f, ref in (("Alpha.chd", "psx_cooked_head.bin"), ("Bravo.chd", "psx_cooked_head.bin"), ("Charlie.chd", "psx_cooked_head.bin"), ("Hotel.chd", "ps2_head.bin")):
    out = os.path.join(T, f + ".head")
    check("%s: first 66 KB decode byte-exact" % f, os.path.exists(out) and open(out, "rb").read() == open(os.path.join(REAL, ref), "rb").read())


# ---------------------------------------------------------------- 3. the app on a mock storage tree
def fresh(env=None, files=None):
    """a new mock Thor: Download filled with the real downloads, an empty SD card"""
    shutil.rmtree(ROOT, ignore_errors=True)
    d = os.path.join(ROOT, "storage", "emulated", "0", "Download")
    os.makedirs(d)
    os.makedirs(os.path.join(ROOT, "storage", SD_ID))
    for f in (files if files is not None else os.listdir(dl)):
        shutil.copy2(os.path.join(dl, f), os.path.join(d, f))
    return d


def host(mode, env=None):
    r = run(HOST, ROOT, mode, env=env, timeout=600)
    if r.returncode != 0:
        print(r.stdout[-2000:], r.stderr[-4000:])
    out = {"LOG": [], "DL": {}, "UNDO": None, "UNDOITEM": {}, "CACHEHITS": 0, "rc": r.returncode, "raw": r.stdout + r.stderr}
    for line in r.stdout.splitlines():
        f = line.split("\t")
        if f[0] == "LOG":
            out["LOG"].append(f[1])
        elif f[0] == "DL":
            out["DL"][f[1]] = {"kind": f[2], "sys": f[3], "st": f[4], "need": int(f[5]), "nofit": f[6] == "1", "note": f[7], "held": f[8] == "1"}
        elif f[0] == "UNDO":
            out["UNDO"] = {"avail": f[1] == "1", "label": f[2], "n": int(f[3]), "ok": int(f[4]), "files": int(f[5])}
        elif f[0] == "UNDOITEM":
            out["UNDOITEM"][f[1]] = (f[2] == "1", f[3])
        elif f[0] == "CACHEHITS":
            out["CACHEHITS"] = int(f[1])
    return out


INT = os.path.join(ROOT, "storage", "emulated", "0", "Roms")
SD = os.path.join(ROOT, "storage", SD_ID, "Roms")
LEFT = {n for n, e in EXP.items() if e["sys"] is None}

print("== recognizing every download (from its contents)")
dld = fresh()
start = tree(dld)
s = host("scan")
check("scan runs", s["rc"] == 0, s["raw"][-300:])
for n, e in sorted(EXP.items()):
    it = s["DL"].get(n)
    if e["sys"] is None:
        check("%-20s stays (not recognized / can't unpack)" % n, it is not None and it["kind"] in ("skip", "archive"), str(it))
    else:
        check("%-20s -> %s" % (n, e["sys"]), it is not None and it["sys"] == e["sys"], str(it))
check("unrecognized CHDs say why", "audio" in s["DL"].get("Juliett.chd", {}).get("note", "") and "compression" in s["DL"].get("Kilo.chd", {}).get("note", ""),
      s["DL"].get("Juliett.chd", {}).get("note", "") + " | " + s["DL"].get("Kilo.chd", {}).get("note", ""))
check("no parts of a set listed on their own", not any(".part2" in n or ".7z.002" in n for n in s["DL"]))

print("== the saved archive-check cache")
check("checks saved to archive-checks.txt", os.path.exists(os.path.join(ROOT, "data", "archive-checks.txt")))
head = open(os.path.join(ROOT, "data", "archive-checks.txt")).readline() if os.path.exists(os.path.join(ROOT, "data", "archive-checks.txt")) else ""
check("cache is tied to the app version", head.startswith("ROMTOOLS-CHECKS\t1\t"), head.strip())
s2 = host("scan")
deep = sum(1 for n in s["DL"] if n.endswith((".chd", ".7z", ".rar", ".001")))
check("a restart reuses the saved checks (%d archives/CHDs)" % deep, s2["CACHEHITS"] >= deep, "hits=%d" % s2["CACHEHITS"])
check("same answers from the cache", all(s2["DL"][n]["sys"] == s["DL"][n]["sys"] for n in s["DL"]))
with open(os.path.join(dld, "Mike.7z"), "ab") as f:
    f.write(b"\0")
st = os.stat(os.path.join(dld, "Mike.7z"))
os.utime(os.path.join(dld, "Mike.7z"), (st.st_atime - 60, st.st_mtime - 60))   # not "still downloading"
host("scan")
lines = [l.split("\t") for l in open(os.path.join(ROOT, "data", "archive-checks.txt")).read().splitlines()[1:]]
mike = [l for l in lines if len(l) > 2 and l[1] == "Mike.7z"]
check("a changed archive is checked again", mike and mike[-1][2] == str(os.path.getsize(os.path.join(dld, "Mike.7z"))), str(mike))

print("== Sort now, then Undo")
dld = fresh()
s = host("sortonly")
check("sort runs", s["rc"] == 0, s["raw"][-300:])
left = set(os.listdir(dld))
check("only the unrecognized ones are left in Downloads", left == LEFT, "left: %s" % sorted(left - LEFT))
sdt = tree(SD)
for n, e in sorted(EXP.items()):
    if e["sys"] is None:
        continue
    files = {os.path.basename(k): v for k, v in sdt.items() if k.split(os.sep)[0] == e["sys"]}
    ok = all(files.get(k) == v for k, v in e["files"].items())
    check("%-20s landed in SD/%s byte-exact" % (n, e["sys"]), ok, "have %s" % sorted(files)[:6])
check("readme/nfo extras weren't copied", not any(k.endswith((".txt", ".nfo")) for k in sdt))
check("the already-present ROM wasn't duplicated", not any("nestest (1)" in k for k in sdt))
kept = os.listdir(os.path.join(INT, "_Processed Archives")) if os.path.isdir(os.path.join(INT, "_Processed Archives")) else []
check("unpacked archives kept in _Processed Archives", {"Mike.7z", "Romeo.part3.rar", "November.7z.004"} <= set(kept), str(sorted(kept)))
check("sort written to the move journal", os.path.exists(os.path.join(ROOT, "data", "move-journal.txt")))
u = s["UNDO"]
nsorted = len([n for n, e in EXP.items() if e["sys"]])
check("undo offered for the whole sort", u and u["avail"] and u["label"] == "Sort now" and u["n"] == nsorted and u["ok"] == nsorted, str(u))
s = host("undo")
check("undo runs", s["rc"] == 0, s["raw"][-300:])
check("Downloads is back exactly as it was (names and contents)", tree(dld) == start, "diff: %s" % sorted(set(tree(dld).items()) ^ set(start.items()))[:4])
check("nothing left on the SD card", tree(SD) == {}, str(sorted(tree(SD))[:5]))
check("nothing left on internal storage but the log", set(tree(INT)) <= {"sort-log.txt"}, str(sorted(tree(INT))[:5]))
check("emptied unpack folders removed", not os.path.isdir(os.path.join(SD, "saturn", "Romeo")))
check("the undone sort isn't offered again", s["UNDO"] is not None and not s["UNDO"]["avail"], str(s["UNDO"]))
check("undo logged", any("back in Downloads" in l for l in s["LOG"]))
s = host("scan")
check("put-back downloads are held from auto-sort", all(s["DL"][n]["held"] for n, e in EXP.items() if e["sys"]), str([n for n, e in EXP.items() if e["sys"] and not s["DL"][n]["held"]]))
shutil.copy2(os.path.join(HERE, "fixtures", "roms", "thumb.gba"), os.path.join(dld, "new-download.gba"))
st = os.stat(os.path.join(dld, "new-download.gba"))
os.utime(os.path.join(dld, "new-download.gba"), (st.st_atime - 60, st.st_mtime - 60))
s = host("auto")
check("auto-sort takes a new download but not the put-back ones", os.path.exists(os.path.join(SD, "gba", "new-download.gba")) and os.path.exists(os.path.join(dld, "arm.gba")) and os.path.exists(os.path.join(dld, "Mike.7z")),
      str(sorted(os.listdir(dld)))[:200])
s = host("sortonly")
check("Sort now still sorts them", os.path.exists(os.path.join(SD, "gba", "arm.gba")) and not os.path.exists(os.path.join(dld, "arm.gba")))
check("the hold is dropped once they're sorted", not os.path.exists(os.path.join(ROOT, "data", "held.txt")) or "arm.gba" not in open(os.path.join(ROOT, "data", "held.txt")).read())

print("== Undo only puts back what is unchanged")
dld = fresh()
host("sortonly")
with open(os.path.join(SD, "gba", "arm.gba"), "ab") as f:
    f.write(b"changed")
s = host("scan")
ok_, why = s["UNDOITEM"].get("arm.gba", (True, ""))
check("a ROM changed after sorting is flagged", not ok_ and "changed" in why, why)
s = host("undo")
check("...and left where it is", os.path.exists(os.path.join(SD, "gba", "arm.gba")) and not os.path.exists(os.path.join(dld, "arm.gba")))
check("...while everything else goes back", os.path.exists(os.path.join(dld, "nestest.nes")) and os.path.exists(os.path.join(dld, "Mike.7z")))

print("== Undo with 'Delete .rar/.7z after unpacking' on")
dld = fresh(files=["Mike.7z", "nestest.nes"])
host("sortonly", env={"DELARC": "1"})
s = host("scan", env={"DELARC": "1"})
check("an unpacked archive that was deleted can't be undone", s["UNDOITEM"].get("Mike.7z", (True, ""))[0] is False, str(s["UNDOITEM"]))
host("undo", env={"DELARC": "1"})
check("its unpacked ROM is kept", os.path.exists(os.path.join(SD, "gba", "thumb.gba")))
check("the loose ROM goes back", os.path.exists(os.path.join(dld, "nestest.nes")))

print("== free-space check (SD card nearly full)")
dld = fresh()
small = {"ROMTOOLS_SPLIT_SD": "1", "ROMTOOLS_FAKE_FREE_SD": str((64 << 20) + 40000)}
s = host("scan", env=small)
check("big download marked 'not enough space'", s["DL"]["Charlie.chd"]["nofit"] and s["DL"]["Charlie.chd"]["need"] == os.path.getsize(os.path.join(dl, "Charlie.chd")), str(s["DL"]["Charlie.chd"]))
check("small one fits", not s["DL"]["nestest.nes"]["nofit"], str(s["DL"]["nestest.nes"]))
check("an unpack needs its unpacked size", s["DL"]["Uniform.7z"]["need"] > os.path.getsize(os.path.join(dl, "Uniform.7z")), str(s["DL"]["Uniform.7z"]))
s = host("sortonly", env=small)
check("it is skipped, with the reason logged", os.path.exists(os.path.join(dld, "Charlie.chd")) and any(l.startswith("Skipped Charlie.chd: not enough space") for l in s["LOG"]))
check("what fits is still sorted", os.path.exists(os.path.join(SD, "nes", "nestest.nes")))
s = host("scan")
check("same drive: moves need no extra space", s["DL"]["Charlie.chd"]["need"] == 0, str(s["DL"]["Charlie.chd"]))

print("== crash recovery from the move journal")
dld = fresh(files=["nestest.nes"])
os.makedirs(os.path.join(ROOT, "data"), exist_ok=True)
os.makedirs(os.path.join(SD, "nes"), exist_ok=True)
src, dst = os.path.join(dld, "nestest.nes"), os.path.join(SD, "nes", "nestest.nes")
open(dst + ".partial_sync", "wb").write(b"half a copy")
open(os.path.join(ROOT, "data", "move-journal.txt"), "w").write("B\t100\t100\tSort now\nI\tnestest.nes\nP\t%s\t%s\n" % (src, dst))
s = host("scan")
check("the half-copied file is removed", not os.path.exists(dst + ".partial_sync"))
check("the original is untouched", sha(src) == sha(os.path.join(dl, "nestest.nes")))
check("and it's logged", any("interrupted move" in l for l in s["LOG"]), str(s["LOG"][-3:]))

print("== moving something to where it already is")
dld = fresh(files=[])
g = os.path.join(INT, "gba")
os.makedirs(os.path.join(g, "Pack"))
open(os.path.join(g, "game.gba"), "wb").write(b"a ROM")
open(os.path.join(g, "Pack", "a.gba"), "wb").write(b"another ROM")
s = host("moveself")
check("a file moved to its own system is kept", os.path.exists(os.path.join(g, "game.gba")), str(s["LOG"][-3:]))
check("a folder moved to its own system keeps its files", os.path.exists(os.path.join(g, "Pack", "a.gba")), str(s["LOG"][-3:]))
check("...and it says so", any("already in" in l for l in s["LOG"]), str(s["LOG"][-3:]))

print("== filing a zip with no game files inside")
dld = fresh(files=[])
import zipfile
with zipfile.ZipFile(os.path.join(dld, "pics.zip"), "w") as z:
    z.writestr("cover.jpg", b"x" * 5000)
    z.writestr("info.txt", b"hello")
st = os.stat(os.path.join(dld, "pics.zip"))
os.utime(os.path.join(dld, "pics.zip"), (st.st_atime - 3600, st.st_mtime - 3600))
s = host("fileas")
check("the zip isn't deleted", os.path.exists(os.path.join(dld, "pics.zip")) or os.path.exists(os.path.join(SD, "gba", "pics.zip")), str(s["LOG"][-3:]))
check("it's filed as it is", os.path.exists(os.path.join(SD, "gba", "pics.zip")), str(s["LOG"][-3:]))

print("== Storage page: browsing, sizes and deleting")


def hostp(mode, *paths):
    r = run(HOST, ROOT, mode, *paths, timeout=600)
    out = {"CAN": {}, "BR": {}, "LOG": [], "DEL": [], "DIR": [], "BRPATH": None, "rc": r.returncode, "raw": r.stdout + r.stderr}
    for line in r.stdout.splitlines():
        f = line.split("\t")
        if f[0] == "CAN":
            out["CAN"][f[1]] = (f[2] == "1", f[3])
        elif f[0] == "LIB":
            out.setdefault("LIB", {})[f[1]] = (int(f[2]), int(f[3]))
        elif f[0] == "DIR":
            out["DIR"].append(f[1])
        elif f[0] == "BR":
            out["BR"][f[1]] = {"dir": f[2] == "1", "sized": f[3] == "1", "bytes": int(f[4]), "files": int(f[5]), "sys": f[6], "game": f[7], "kind": int(f[8])}
        elif f[0] == "BRPATH":
            out["BRPATH"] = (f[1], f[2] == "1")
        elif f[0] == "LOG":
            out["LOG"].append(f[1])
        elif f[0] == "DEL":
            out["DEL"].append((f[1], int(f[2]), int(f[3]), f[4] == "1"))
    return out


dld = fresh(files=[])
IROOT = os.path.join(ROOT, "storage", "emulated", "0")
SROOT = os.path.join(ROOT, "storage", SD_ID)
for rel, size in (("gba/Pokemon Emerald (USA).gba", 300000), ("gba/Metroid Fusion (USA).gba", 500000), ("psx/FF7/disc1.bin", 700000), ("psx/FF7/disc2.bin", 200000)):
    p = os.path.join(SD, rel)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    open(p, "wb").write(b"r" * size)
os.makedirs(os.path.join(IROOT, "Android", "data", "some.app"))
open(os.path.join(IROOT, "Android", "data", "some.app", "save.dat"), "wb").write(b"s" * 1000)
os.makedirs(os.path.join(IROOT, "Movies"))
open(os.path.join(IROOT, "Movies", "clip.mp4"), "wb").write(b"m" * 4000)
# a link from the Thor's storage to a folder outside it (never to a real system folder: this is a delete test)
away = os.path.join(T, "away")
shutil.rmtree(away, ignore_errors=True)
os.makedirs(away)
open(os.path.join(away, "keep.txt"), "w").write("outside the storage")
os.symlink(away, os.path.join(IROOT, "Movies", "outside-link"))
outside = os.path.join(T, "outside.txt")
open(outside, "w").write("not on the Thor")
os.makedirs(INT, exist_ok=True)
s = hostp("browse", SD)
check("Roms on the SD card lists its console folders", set(s["BR"]) == {"gba", "psx"} and s["BR"]["gba"]["sys"] == "gba", str(s["BR"]))
check("...with each folder's size and file count", s["BR"].get("gba", {}).get("bytes") == 800000 and s["BR"].get("psx", {}).get("bytes") == 900000 and s["BR"]["psx"]["files"] == 2, str(s["BR"]))
s = hostp("browse", os.path.join(SD, "gba"))
check("a console folder lists its games by name with their size", s["BRPATH"] and s["BRPATH"][1] and s["BR"].get("Metroid Fusion (USA).gba", {}).get("game") == "Metroid Fusion (USA)" and s["BR"]["Metroid Fusion (USA).gba"]["bytes"] == 500000, str(s["BR"]))
sw = os.path.join(INT, "switch")
for rel, size in (("Updates/Game v1.2 update.nsp", 3000), ("01007EF00011E000/cheats.txt", 50),
                  ("Big Adventure (USA)/game.xci", 9000), ("Kirby\u2122 Star Allies [0100A8E016236000].nsp", 7000)):
    p = os.path.join(sw, rel)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    open(p, "wb").write(b"n" * size)
s = hostp("browse", sw)
kinds = {k: v["kind"] for k, v in s["BR"].items() if v["dir"]}
check("in a console folder, Updates and title-ID folders aren't treated as games", kinds == {"Updates": 1, "01007EF00011E000": 2, "Big Adventure (USA)": 0}, str(s["BR"]))
check("...and names with \u2122 keep it", s["BR"].get("Kirby\u2122 Star Allies [0100A8E016236000].nsp", {}).get("game") == "Kirby\u2122 Star Allies [0100A8E016236000]", str(list(s["BR"])))
shutil.rmtree(sw)
s = hostp("browse", os.path.join(IROOT, "Movies"))
check("links are left out of the list", set(s["BR"]) == {"clip.mp4"}, str(s["BR"]))
s = hostp("browse", away)
check("folders outside internal storage and the SD card aren't listed", s["BR"] == {}, str(list(s["BR"])[:4]))
s = hostp("browse", os.path.join(IROOT, "Movies", "outside-link"))
check("...nor a folder reached through a link", s["BR"] == {}, str(list(s["BR"])[:4]))
gone = [os.path.join(SD, "gba", "Metroid Fusion (USA).gba"), os.path.join(SD, "psx", "FF7")]
kept = [os.path.join(IROOT, "Android", "data", "some.app"), IROOT, SROOT, INT, SD, dld, os.path.dirname(dld), outside,
        os.path.join(IROOT, "Movies", "..", "Download"), os.path.join(IROOT, "Movies", "outside-link", "keep.txt")]
s = hostp("delpath", *(gone + kept))
check("delete runs", s["rc"] == 0, s["raw"][-300:])
check("a game and a folder are deleted", not any(os.path.exists(p) for p in gone))
check("everything else in those folders is kept", os.path.exists(os.path.join(SD, "gba", "Pokemon Emerald (USA).gba")) and os.path.isdir(os.path.join(SD, "psx")))
check("refused: Android's app data, storage tops, ROM and Download folders, outside paths",
      all(not s["CAN"][p][0] for p in kept) and os.path.exists(os.path.join(IROOT, "Android", "data", "some.app", "save.dat")) and os.path.exists(outside)
      and os.path.isdir(dld) and os.path.isdir(INT) and os.path.isdir(SD) and os.path.exists(os.path.join(away, "keep.txt")), str({k[len(ROOT):]: v for k, v in s["CAN"].items()}))
check("each deletion is logged with its size and where it was", any(l.startswith("Deleted Metroid Fusion (USA).gba (488 KB) from SD card / Roms / gba") for l in s["LOG"])
      and any(l.startswith("Deleted folder FF7 (879 KB, 2 files) from SD card / Roms / psx") for l in s["LOG"]), str(s["LOG"][-6:]))
check("...and every refusal says why", sum(1 for l in s["LOG"] if l.startswith("Didn't delete")) == len(kept), str(s["LOG"][-4:]))
check("deletions are kept for the Activity page", [(os.path.basename(p), b, f, ok) for p, b, f, ok in s["DEL"]] == [("Metroid Fusion (USA).gba", 500000, 1, True), ("FF7", 900000, 2, True)], str(s["DEL"]))
check("...and written to sort-log.txt", "Deleted folder FF7" in open(os.path.join(INT, "sort-log.txt")).read())
s = hostp("browse", SD)
check("the deletions are still listed after a restart", len(s["DEL"]) == 2, str(s["DEL"]))
check("folder sizes are measured again after a delete", s["BR"].get("psx", {}).get("bytes") == 0 and s["BR"].get("gba", {}).get("bytes") == 300000, str(s["BR"]))

os.symlink(away, os.path.join(SD, "gba", "linkout"))
s = hostp("libdel", "gba", "1", "Pokemon Emerald (USA).gba", "linkout")
check("Library: deleting a game from a system's page works, and is logged and kept for Activity",
      not os.path.exists(os.path.join(SD, "gba", "Pokemon Emerald (USA).gba")) and "Pokemon Emerald (USA).gba" not in s["DIR"]
      and any(l.startswith("Deleted Pokemon Emerald (USA).gba") for l in s["LOG"]) and len(s["DEL"]) >= 3, str(s["LOG"][-3:]) + str(s["DIR"]))
check("...and deleting a link there never touches what it points to", os.path.exists(os.path.join(away, "keep.txt")), str(s["LOG"][-3:]))
left = [n for n in os.listdir(os.path.join(SD, "gba")) if not n.startswith(".") and not os.path.islink(os.path.join(SD, "gba", n))]
check("the Library counts games (not files) per system", s.get("LIB", {}).get("gba") == (0, len(left)), str(s.get("LIB")) + str(left))
if os.path.islink(os.path.join(SD, "gba", "linkout")):
    os.unlink(os.path.join(SD, "gba", "linkout"))

print("== box art from the LaunchBox Games Database (a small stand-in for Metadata.zip)")
NET = os.path.join(T, "fakenet")
shutil.rmtree(NET, ignore_errors=True)
os.makedirs(NET)


def ppm(path, w, h, rgb):
    with open(path, "wb") as f:
        f.write(b"P6 %d %d 255\n" % (w, h) + bytes(rgb) * (w * h))


GAMES = [(1, "Metroid Fusion", "Nintendo Game Boy Advance"), (2, "The Legend of Zelda: The Minish Cap", "Nintendo Game Boy Advance"),
         (3, "Pok\u00e9mon Emerald Version", "Nintendo Game Boy Advance"), (4, "Advance Wars", "Nintendo Game Boy Advance"),
         (5, "Chrono Trigger", "Super Nintendo Entertainment System"), (6, "Some PC Game", "Windows")]
IMAGES = [(1, "aaaa-eu.jpg", "Box - Front", "Europe"), (1, "aaaa-na.jpg", "Box - Front", "North America"), (2, "bbbb-shot.jpg", "Screenshot - Gameplay", ""),
          (2, "bbbb-rec.jpg", "Box - Front - Reconstructed", ""), (3, "cccc.jpg", "Box - Front", "World"), (5, "dddd.jpg", "Box - Front", "North America"),
          (6, "eeee.jpg", "Box - Front", "")]
xml = ["<?xml version=\"1.0\" encoding=\"utf-8\"?>", "<LaunchBox>"]
for gid, name, plat in GAMES:
    xml.append("  <Game>\n    <Name>%s</Name>\n    <ReleaseYear>2002</ReleaseYear>\n    <DatabaseID>%d</DatabaseID>\n    <Platform>%s</Platform>\n  </Game>" % (name.replace("&", "&amp;"), gid, plat))
xml.append("  <GameAlternateName>\n    <AlternateName>Zelda no Densetsu: Fushigi no Boushi</AlternateName>\n    <DatabaseID>2</DatabaseID>\n    <Region>Japan</Region>\n  </GameAlternateName>")
for gid, fn, typ, reg in IMAGES:
    xml.append("  <GameImage>\n    <DatabaseID>%d</DatabaseID>\n    <FileName>%s</FileName>\n    <Type>%s</Type>\n    <Region>%s</Region>\n  </GameImage>" % (gid, fn, typ, reg))
xml.append("</LaunchBox>")
with zipfile.ZipFile(os.path.join(NET, "Metadata.zip"), "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("Metadata.xml", "\n".join(xml).encode("utf-8"))
ppm(os.path.join(NET, "aaaa-eu.jpg"), 60, 80, (200, 0, 0))
ppm(os.path.join(NET, "aaaa-na.jpg"), 300, 400, (0, 0, 200))     # the one to use: North America, scaled down to fit
ppm(os.path.join(NET, "bbbb-rec.jpg"), 80, 80, (0, 160, 0))
ppm(os.path.join(NET, "cccc.jpg"), 90, 60, (230, 200, 20))
shutil.rmtree(os.path.join(ROOT, "data", "art"), ignore_errors=True)
names = ["Metroid Fusion (USA).gba", "Legend of Zelda, The - The Minish Cap (USA).gba", "Pokemon - Emerald Version (USA, Europe).gba",
         "Zelda no Densetsu - Fushigi no Boushi (Japan).gba", "Advance Wars (USA).gba", "My Homebrew.gba"]


def hosta(*a, env=None):
    e = dict(os.environ, ROMTOOLS_FAKE_NET=NET)
    if env:
        e.update(env)
    r = run(HOST, ROOT, "art", *a, env=e)
    out = {"KEY": {}, "ART": None, "COVER": {}, "NOCOVER": {}, "LOG": [], "rc": r.returncode, "raw": r.stdout + r.stderr}
    for line in r.stdout.splitlines():
        f = line.split("\t")
        if f[0] == "KEY":
            out["KEY"][f[1]] = f[2]
        elif f[0] == "ART":
            out["ART"] = (int(f[1]), int(f[2]), f[3])
        elif f[0] == "COVER":
            out["COVER"][f[1]] = (int(f[2]), int(f[3]), f[4])
        elif f[0] == "NOCOVER":
            out["NOCOVER"][f[1]] = f[2] == "1"
        elif f[0] == "LOG":
            out["LOG"].append(f[1])
    return out


s = hosta(*names)
check("art runs", s["rc"] == 0, s["raw"][-400:])
check("No-Intro and LaunchBox titles give the same key", s["KEY"].get(names[1]) == "legendofzeldaminishcap" and s["KEY"].get(names[2]) == "pokemonemeraldversion", str(s["KEY"]))
check("the game list is read into an index", s["ART"] is not None and s["ART"][0] == 2 and s["ART"][1] == 4, str(s["ART"]))
check("...and Metadata.zip isn't kept (only the small index)", not os.path.exists(os.path.join(ROOT, "data", "art", "Metadata.zip")) and os.path.exists(os.path.join(ROOT, "data", "art", "index.txt")))
idx = open(os.path.join(ROOT, "data", "art", "index.txt")).read()
check("only systems ROM Tools knows are indexed", "eeee.jpg" not in idx and "snes\tchronotrigger\tdddd.jpg" in idx, idx[:300])
c = s["COVER"]
check("the North American box front is picked, scaled to fit", c.get(names[0], (0, 0, ""))[:2] == (180, 240) and c[names[0]][2].endswith("c80000"), str(c.get(names[0])))
check("a reconstructed box front is used when there's no other", names[1] in c and c[names[1]][2].endswith("00a000"), str(c.get(names[1])))
check("accents and punctuation don't stop a match", names[2] in c, str(s["NOCOVER"]))
check("alternate names match too", names[3] in c, str(s["NOCOVER"]))
check("a game without box art, and one not in the database, show a placeholder", s["NOCOVER"].get(names[4]) is True and s["NOCOVER"].get(names[5]) is True, str(s["NOCOVER"]))
check("covers are saved on the device", os.path.exists(os.path.join(ROOT, "data", "art", "gba", "aaaa-na.jpg.thumb.jpg")))
shutil.rmtree(NET + "_off", ignore_errors=True)
s = hosta(names[0], env={"ROMTOOLS_FAKE_NET": NET + "_off"})
check("saved covers show without the network", names[0] in s["COVER"], str(s["NOCOVER"]))
s = hosta(names[0], env={"ART_AGAIN": "1", "ROMTOOLS_FAKE_NET": NET + "_off"})
check("no network: says so and keeps what it had", s["ART"] is not None and s["ART"][0] == 3 and "Wi-Fi" in s["ART"][2] and os.path.exists(os.path.join(ROOT, "data", "art", "index.txt")), str(s["ART"]))

print("== every screen renders (top and bottom screen, sanitizers on)")
dld = fresh()
host("sortonly")
for f in ("Lima.zip", "Charlie.chd", "Uniform.7z"):
    shutil.copy2(os.path.join(dl, f), os.path.join(dld, f))
shots = os.path.join(T, "shots")
shutil.rmtree(shots, ignore_errors=True)
os.makedirs(shots)
for mode in ("shots", "shots2", "shots3"):
    r = subprocess.run([os.path.abspath(HOST), ROOT, mode, SD, os.path.join(SD, "gba")], cwd=shots, capture_output=True, text=True, timeout=600,
                       env=dict(os.environ, ROMTOOLS_SPLIT_SD="1", ROMTOOLS_FAKE_FREE_SD=str((64 << 20) + 300000), ROMTOOLS_FAKE_NET=NET))
    check("%s renders" % mode, r.returncode == 0, r.stderr[-400:])
# the Glass UI Kit style, light and dark: every screen renders, and it really looks different
for mode in ("shots", "shots2", "shots3"):
    for light in (False, True):
        d = os.path.join(T, "shots_glass_" + ("light" if light else "dark"))
        os.makedirs(d, exist_ok=True)
        env = dict(os.environ, GLASS="1", ROMTOOLS_SPLIT_SD="1", ROMTOOLS_FAKE_FREE_SD=str((64 << 20) + 300000), ROMTOOLS_FAKE_NET=NET)
        if light:
            env["SYSLIGHT"] = "1"
        r = subprocess.run([os.path.abspath(HOST), ROOT, mode, SD, os.path.join(SD, "gba")], cwd=d, capture_output=True, text=True, timeout=600, env=env)
        check("Glass style %s renders (%s)" % (mode, "light" if light else "dark"), r.returncode == 0, r.stderr[-400:])
gd = os.path.join(T, "shots_glass_dark")
check("Glass screens written (preview, undo, Style switch)", all(os.path.exists(os.path.join(gd, f)) for f in ("top_sort.ppm", "top_preview.ppm", "bottom_undo.ppm", "top_settings_look.ppm")))
if os.path.exists(os.path.join(gd, "top_sort.ppm")) and os.path.exists(os.path.join(shots, "top_sort.ppm")):
    check("Glass looks different from Clean", open(os.path.join(gd, "top_sort.ppm"), "rb").read() != open(os.path.join(shots, "top_sort.ppm"), "rb").read())
need = ["top_storage.ppm", "bottom_storage_games.ppm", "top_storage_delete.ppm", "bottom_deleted.ppm", "top_preview.ppm", "bottom_preview.ppm", "top_undo.ppm", "bottom_undo.ppm", "top_activity_undo.ppm", "bottom_sort.ppm", "top_settings.ppm"]
check("new screens written", all(os.path.getsize(os.path.join(shots, f)) > 100000 for f in need if os.path.exists(os.path.join(shots, f))) and all(os.path.exists(os.path.join(shots, f)) for f in need))

print()
if failures:
    print("%d check%s FAILED:" % (len(failures), "" if len(failures) == 1 else "s"))
    for f in failures:
        print("  - " + f)
    sys.exit(1)
print("All checks passed.")
