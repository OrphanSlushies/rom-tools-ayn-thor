#!/usr/bin/env python3
"""Builds the real-file test set in test/fixtures/real/ with the real tools: RARLAB rar (RAR5 and RAR4,
solid, multi-volume, password), 7-Zip (LZMA, LZMA2, BCJ2-free multi-volume .001), MAME chdman (CD and
DVD CHDs with different codecs, a GD-ROM, an audio CD) and genisoimage (ISO 9660 file systems).

The ROMs inside are freely distributed homebrew test ROMs from test/fixtures/roms (see its README).
Download names carry no console keywords, so every system has to be worked out from the contents.
The result is checked in, so the tests themselves don't need these tools; run this again only to
change the set:  python3 test/mkreal.py
"""
import hashlib, json, os, shutil, struct, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROMS = os.path.join(HERE, "fixtures", "roms")
OUT = os.path.join(HERE, "fixtures", "real")
DL = os.path.join(OUT, "Download")


def run(*a, cwd=None):
    r = subprocess.run(a, cwd=cwd, capture_output=True, text=True)
    if r.returncode:
        sys.exit("failed: %s\n%s%s" % (" ".join(a), r.stdout[-2000:], r.stderr[-2000:]))
    return r.stdout


def need(*tools):
    miss = [t for t in tools if not shutil.which(t)]
    if miss:
        sys.exit("mkreal.py needs: " + ", ".join(miss))


def rom(name):
    return open(os.path.join(ROMS, name), "rb").read()


# ---------------------------------------------------------------- disc images
def iso(tmp, name, sysid, volid, files, extra_sectors=0):
    """an ISO 9660 image made by genisoimage, with the given system identifier"""
    src = os.path.join(tmp, name + "_src")
    os.makedirs(src, exist_ok=True)
    for fn, data in files.items():
        open(os.path.join(src, fn), "wb").write(data)
    out = os.path.join(tmp, name + ".iso")
    run("genisoimage", "-quiet", "-sysid", sysid, "-V", volid, "-o", out, src)
    if extra_sectors:
        with open(out, "ab") as f:
            f.write(bytes(2048 * extra_sectors))
    return open(out, "rb").read()


def bcd(n):
    return ((n // 10) << 4) | (n % 10)


def raw_sectors(cooked, mode):
    """2048-byte sectors -> 2352-byte raw sectors (sync, header; mode 2 form 1 adds the subheader)"""
    out = bytearray()
    sync = b"\x00" + b"\xff" * 10 + b"\x00"
    for i in range(0, len(cooked), 2048):
        lba = i // 2048 + 150
        hdr = bytes([bcd(lba // 4500), bcd(lba // 75 % 60), bcd(lba % 75), mode])
        data = cooked[i:i + 2048].ljust(2048, b"\0")
        if mode == 1:
            out += sync + hdr + data + bytes(288)
        else:
            out += sync + hdr + bytes([0, 0, 8, 0, 0, 0, 8, 0]) + data + bytes(280)
    return bytes(out)


def cue(tmp, name, binname, trackmode):
    p = os.path.join(tmp, name + ".cue")
    open(p, "w").write('FILE "%s" BINARY\n  TRACK 01 %s\n    INDEX 01 00:00:00\n' % (binname, trackmode))
    return p


def chd_cd(tmp, src, out, codec=None):
    a = ["chdman", "createcd", "-f", "-i", src, "-o", out]
    if codec:
        a += ["-c", codec]
    run(*a)


def chd_dvd(tmp, src, out, codec=None):
    a = ["chdman", "createdvd", "-f", "-i", src, "-o", out]
    if codec:
        a += ["-c", codec]
    run(*a)


def main():
    need("rar", "7z", "chdman", "genisoimage")
    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    os.makedirs(DL)
    tmp = tempfile.mkdtemp(prefix="rt_real_")
    expect = {}   # download name -> {"sys": folder or None, "files": {basename: sha256}}

    def exp(name, sysf, files):
        expect[name] = {"sys": sysf, "files": {k: hashlib.sha256(v).hexdigest() for k, v in files.items()}}

    # ---- PlayStation: an ISO 9660 disc with the PlayStation system id, as MODE2/2352 (like Redump)
    psx_iso = iso(tmp, "psx", "PLAYSTATION", "SLUS_00001", {"SYSTEM.CNF": b"BOOT = cdrom:\\SLUS_000.01;1\r\nTCB = 4\r\nEVENT = 10\r\nSTACK = 801FFFF0\r\n",
                                                             "SLUS_000.01": rom("nestest.nes") * 8}, extra_sectors=40)
    psx_bin = raw_sectors(psx_iso, 2)
    open(os.path.join(tmp, "psx.bin"), "wb").write(psx_bin)
    psx_cue = cue(tmp, "psx", "psx.bin", "MODE2/2352")
    chd_cd(tmp, psx_cue, os.path.join(DL, "Alpha.chd"))                      # chdman's defaults (cdlz, cdzl, cdfl)
    chd_cd(tmp, psx_cue, os.path.join(DL, "Bravo.chd"), "cdzl")              # zlib only
    chd_cd(tmp, psx_cue, os.path.join(DL, "Charlie.chd"), "none")            # uncompressed
    for n in ("Alpha.chd", "Bravo.chd", "Charlie.chd"):
        exp(n, "psx", {n: open(os.path.join(DL, n), "rb").read()})
    # ---- Saturn: MODE1/2352 with the Saturn boot header in sector 0
    sat = (b"SEGA SEGASATURN SEGA TP T-000   T-00000G  V1.000" .ljust(256, b" ") + bytes(1792)) + bytes(2048 * 299)
    open(os.path.join(tmp, "sat.bin"), "wb").write(raw_sectors(sat, 1))
    chd_cd(tmp, cue(tmp, "sat", "sat.bin", "MODE1/2352"), os.path.join(DL, "Delta.chd"))
    exp("Delta.chd", "saturn", {"Delta.chd": open(os.path.join(DL, "Delta.chd"), "rb").read()})
    # ---- Sega CD: a cooked (2048) MODE1 track
    scd = b"SEGADISCSYSTEM  " + bytes(2032) + bytes(2048 * 299)
    open(os.path.join(tmp, "scd.bin"), "wb").write(scd)
    chd_cd(tmp, cue(tmp, "scd", "scd.bin", "MODE1/2048"), os.path.join(DL, "Echo.chd"))
    exp("Echo.chd", "segacd", {"Echo.chd": open(os.path.join(DL, "Echo.chd"), "rb").read()})
    # ---- 3DO: the Opera file system label
    tdo = bytes([1, 0x5A, 0x5A, 0x5A, 0x5A, 0x5A, 1]) + bytes(2041) + bytes(2048 * 299)
    open(os.path.join(tmp, "3do.bin"), "wb").write(raw_sectors(tdo, 1))
    chd_cd(tmp, cue(tmp, "3do", "3do.bin", "MODE1/2352"), os.path.join(DL, "Foxtrot.chd"))
    exp("Foxtrot.chd", "3do", {"Foxtrot.chd": open(os.path.join(DL, "Foxtrot.chd"), "rb").read()})
    # ---- Dreamcast: a GD-ROM (.gdi with the high-density area at LBA 45000)
    t1 = raw_sectors(bytes(2048 * 300), 1)
    t2 = bytes(2352 * 300)
    t3 = raw_sectors(b"SEGA SEGAKATANA SEGA ENTERPRISES" + bytes(2016) + bytes(2048 * 299), 1)
    for fn, d in (("track01.bin", t1), ("track02.raw", t2), ("track03.bin", t3)):
        open(os.path.join(tmp, fn), "wb").write(d)
    open(os.path.join(tmp, "dc.gdi"), "w").write("3\n1 0 4 2352 track01.bin 0\n2 600 0 2352 track02.raw 0\n3 45000 4 2352 track03.bin 0\n")
    chd_cd(tmp, os.path.join(tmp, "dc.gdi"), os.path.join(DL, "Golf.chd"))
    exp("Golf.chd", "dreamcast", {"Golf.chd": open(os.path.join(DL, "Golf.chd"), "rb").read()})
    # ---- PlayStation 2 and PSP: DVD CHDs (chdman createdvd)
    ps2_iso = iso(tmp, "ps2", "PLAYSTATION", "SLUS_20001", {"SYSTEM.CNF": b"BOOT2 = cdrom0:\\SLUS_200.01;1\r\nVER = 1.00\r\nVMODE = NTSC\r\n", "SLUS_200.01": rom("arm.gba") * 4})
    open(os.path.join(tmp, "ps2.iso"), "wb").write(ps2_iso)
    chd_dvd(tmp, os.path.join(tmp, "ps2.iso"), os.path.join(DL, "Hotel.chd"))
    exp("Hotel.chd", "ps2", {"Hotel.chd": open(os.path.join(DL, "Hotel.chd"), "rb").read()})
    psp_iso = iso(tmp, "psp", "PSP GAME", "UCUS98600", {"UMD_DATA.BIN": b"UCUS-98600|0000000000000001|0001|G"})
    open(os.path.join(tmp, "psp.iso"), "wb").write(psp_iso)
    chd_dvd(tmp, os.path.join(tmp, "psp.iso"), os.path.join(DL, "India.chd"))
    exp("India.chd", "psp", {"India.chd": open(os.path.join(DL, "India.chd"), "rb").read()})
    # ---- not identifiable: an audio CD, and a CHD compressed with Zstandard (not read by ROM Tools)
    open(os.path.join(tmp, "aud.bin"), "wb").write(bytes((i * 7) & 255 for i in range(2352 * 200)))
    chd_cd(tmp, cue(tmp, "aud", "aud.bin", "AUDIO"), os.path.join(DL, "Juliett.chd"))
    exp("Juliett.chd", None, {})
    chd_cd(tmp, psx_cue, os.path.join(DL, "Kilo.chd"), "cdzs")
    exp("Kilo.chd", None, {})

    # ---- loose homebrew ROMs
    for fn, sysf in (("nestest.nes", "nes"), ("cpu_instrs.gb", "gb"), ("arm.gba", "gba")):
        shutil.copy(os.path.join(ROMS, fn), os.path.join(DL, fn))
        exp(fn, sysf, {fn: rom(fn)})

    # ---- archives made by the real tools
    w = os.path.join(tmp, "w")
    def stage(files):
        if os.path.isdir(w):
            shutil.rmtree(w)
        os.makedirs(w)
        for rel, data in files.items():
            p = os.path.join(w, rel)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            open(p, "wb").write(data)
        return list(files)

    # zip (7-Zip, deflate): an N64 ROM, kept zipped (N64 emulators read zips)
    stage({"CPUADD.N64": rom("CPUADD.N64")})
    run("7z", "a", "-tzip", "-mx=9", os.path.join(DL, "Lima.zip"), "CPUADD.N64", cwd=w)
    exp("Lima.zip", "n64", {"Lima.zip": open(os.path.join(DL, "Lima.zip"), "rb").read()})
    # 7z LZMA2 with a readme that's left out
    stage({"thumb.gba": rom("thumb.gba"), "readme.txt": b"GBA tests by jsmolka (MIT)\n"})
    run("7z", "a", "-t7z", "-m0=LZMA2", "-mx=9", os.path.join(DL, "Mike.7z"), "thumb.gba", "readme.txt", cwd=w)
    exp("Mike.7z", "gba", {"thumb.gba": rom("thumb.gba")})
    # 7z split into .001/.002/... (LZMA2), an N64 ROM: unpacked, as the parts can't be opened by emulators
    stage({"Mike N64/CPUADD-copy.z64": rom("CPUADD.N64")})
    run("7z", "a", "-t7z", "-mx=5", "-v2k", os.path.join(DL, "November.7z"), "Mike N64", cwd=w)
    exp("November.7z.001", "n64", {"CPUADD-copy.z64": rom("CPUADD.N64")})
    # 7z with plain LZMA (not LZMA2), the same ROM as a loose download: already there, so it isn't duplicated
    stage({"nestest.nes": rom("nestest.nes")})
    run("7z", "a", "-t7z", "-m0=LZMA", os.path.join(DL, "Oscar.7z"), "nestest.nes", cwd=w)
    exp("Oscar.7z", "nes", {"nestest.nes": rom("nestest.nes")})
    # RAR5, a folder inside
    stage({"Papa/arm-copy.gba": rom("arm.gba"), "Papa/info.nfo": b"nfo\n"})
    run("rar", "a", "-ma5", "-m5", "-idq", os.path.join(DL, "Papa.rar"), "Papa", cwd=w)
    exp("Papa.rar", "gba", {"arm-copy.gba": rom("arm.gba")})
    # RAR5, fastest method
    stage({"Quebec.gb": rom("cpu_instrs.gb")})
    run("rar", "a", "-ma5", "-m1", "-idq", os.path.join(DL, "Quebec.rar"), "Quebec.gb", cwd=w)
    exp("Quebec.rar", "gb", {"Quebec.gb": rom("cpu_instrs.gb")})
    # RAR5 in parts (.part1.rar ...): a Saturn disc (cue + bin), found by the disc's header
    stage({"Romeo/Romeo.cue": open(os.path.join(tmp, "sat.cue"), "rb").read().replace(b"sat.bin", b"Romeo.bin"), "Romeo/Romeo.bin": raw_sectors(sat, 1)})
    run("rar", "a", "-ma5", "-m0", "-v150k", "-idq", os.path.join(DL, "Romeo.rar"), "Romeo", cwd=w)
    exp("Romeo.part1.rar", "saturn", {"Romeo.bin": raw_sectors(sat, 1)})
    # RAR5 in many small parts (.part001.rar ...; rar 7 can't write old-style .r00 names any more,
    # those are covered by the synthetic tests): a PlayStation disc
    stage({"Sierra.cue": open(psx_cue, "rb").read().replace(b"psx.bin", b"Sierra.bin"), "Sierra.bin": psx_bin})
    run("rar", "a", "-ma5", "-m5", "-vn", "-v3k", "-idq", os.path.join(DL, "Sierra.rar"), "Sierra.cue", "Sierra.bin", cwd=w)
    exp("Sierra.part001.rar", "psx", {"Sierra.bin": psx_bin})
    # RAR5 solid with two ROMs
    stage({"Tango A.gba": rom("arm.gba"), "Tango B.gba": rom("thumb.gba")})
    run("rar", "a", "-ma5", "-s", "-m5", "-idq", os.path.join(DL, "Tango.rar"), "Tango A.gba", "Tango B.gba", cwd=w)
    exp("Tango.rar", "gba", {"Tango A.gba": rom("arm.gba"), "Tango B.gba": rom("thumb.gba")})
    # 7z with a PlayStation disc inside (the header is read from inside the archive)
    stage({"Uniform/Uniform.cue": open(psx_cue, "rb").read().replace(b"psx.bin", b"Uniform.bin"), "Uniform/Uniform.bin": psx_bin})
    run("7z", "a", "-t7z", "-mx=7", os.path.join(DL, "Uniform.7z"), "Uniform", cwd=w)
    exp("Uniform.7z", "psx", {"Uniform.bin": psx_bin})
    # password-protected RAR: can't be unpacked, stays in Downloads
    stage({"Victor.gba": rom("arm.gba")})
    run("rar", "a", "-ma5", "-pSecret1", "-hp", "-idq", os.path.join(DL, "Victor.rar"), "Victor.gba", cwd=w)
    exp("Victor.rar", None, {})

    # RAR 2.x/4 archives made by WinRAR (libarchive's test set): what unrar unpacks is the reference
    r4 = os.path.join(HERE, "fixtures", "rar4")
    sets = {}
    for f in sorted(os.listdir(r4)):
        if not f.endswith(".rar") or (".part" in f and not f.endswith(".part0001.rar")):
            continue
        vols = [f] if ".part" not in f else sorted(x for x in os.listdir(r4) if x.startswith(f.split(".part")[0] + ".part"))
        o = os.path.join(tmp, "unrar_" + f)
        os.makedirs(o)
        r = subprocess.run(["unrar", "x", "-idq", "-y", os.path.join(r4, f), o + "/"], capture_output=True)
        files = {}
        for dp, dn, fn in os.walk(o):
            for x in fn:
                p = os.path.join(dp, x)
                if os.path.islink(p):
                    continue
                files[os.path.relpath(p, o)] = hashlib.sha256(open(p, "rb").read()).hexdigest()
        sets[f] = {"vols": vols, "unrar_ok": r.returncode == 0, "files": files}
    json.dump(sets, open(os.path.join(r4, "expected.json"), "w"), indent=1, sort_keys=True)

    # the decoded CHD sectors must match the images they were made from
    open(os.path.join(OUT, "psx_cooked_head.bin"), "wb").write(psx_iso[:0x10800])
    open(os.path.join(OUT, "ps2_head.bin"), "wb").write(ps2_iso[:0x10800])
    json.dump(expect, open(os.path.join(OUT, "expected.json"), "w"), indent=1, sort_keys=True)
    shutil.rmtree(tmp)
    tot = sum(os.path.getsize(os.path.join(DL, f)) for f in os.listdir(DL))
    print("%d downloads, %d KB, in %s" % (len(os.listdir(DL)), tot // 1024, OUT))


if __name__ == "__main__":
    main()
