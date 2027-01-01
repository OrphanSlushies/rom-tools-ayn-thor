#!/usr/bin/env python3
"""Checks app/thor-backup.sh on a stand-in Thor: real mksh and toybox, a folder tree, and small stand-ins for pm,
dumpsys, am and cmd. Needs root (files of several users) and mksh + toybox (0.8.6 is the Thor's version).
usage: test_backup.py <work folder> [toybox] [host test program: also presses the app's own buttons]"""
import hashlib, os, shutil, signal, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
T = os.path.abspath(sys.argv[1])
TOYBOX = sys.argv[2] if len(sys.argv) > 2 else shutil.which("toybox")
MKSH = shutil.which("mksh")
if os.getuid() or not TOYBOX or not os.path.exists(TOYBOX) or not MKSH:
    print("== backup script checks skipped (need root, mksh and toybox)")
    sys.exit(0)
R, BIN, ST = T + "/thor", T + "/bin", T + "/state"
B = R + "/data/data/com.romtools.thor/files/backup"
CARD = R + "/mnt/media_rw/6AFB-E741"
STORE = CARD + "/Android/data/com.romtools.backups"
failures = []
procs = []


def check(name, ok, detail=""):
    print("  %-72s %s%s" % (name, "PASS" if ok else "FAIL", "  (%s)" % (detail,) if detail and not ok else ""))
    if not ok:
        failures.append(name)


def put(path, data=b"x", uid=0, mode=0o600, mtime=None):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data if isinstance(data, bytes) else data.encode())
    os.chmod(path, mode)
    os.chown(path, uid, uid)
    if mtime:
        os.utime(path, (mtime, mtime))


def get(path):
    try:
        return open(path).read()
    except OSError:
        return ""


def tree(base):
    out = {}
    for dp, dn, fn in os.walk(base):
        for n in dn + fn:
            p = os.path.join(dp, n)
            s = os.lstat(p)
            rel = os.path.relpath(p, base)
            if rel.split("/")[0] in ("cache", "code_cache"):
                continue
            what = os.readlink(p) if os.path.islink(p) else hashlib.sha256(open(p, "rb").read()).hexdigest() if os.path.isfile(p) else "dir"
            out[rel] = (what, s.st_uid, s.st_gid, oct(s.st_mode) if not os.path.islink(p) else "", int(s.st_mtime) if os.path.isfile(p) else 0)
    return out


FAKE = r'''#!/bin/sh
# $0 = pm | dumpsys | am | cmd | chcon ; state in %(ST)s
ST=%(ST)s; R=%(R)s
echo "${0##*/} $*" >> $ST/calls
case "${0##*/} $1" in
  "pm list") third=; uids=; for a; do [ "$a" = -3 ] && third=1; [ "$a" = -U ] && uids=1; done
    for f in $ST/apps/*; do p=${f##*/}; [ -f $f ] || continue; . $f; [ -n "$third" ] && [ -n "$SYSTEM" ] && continue; echo "package:$p uid:$UIDN"; done ;;
  "pm path") f=$ST/apps/$2; [ -f $f ] || exit 1; . $f; for a in $APKS; do echo "package:$a"; done ;;
  "pm install") for a; do last=$a; done; . $ST/installable; [ -f "$last" ] || { echo "Failure [no file]"; exit 1; }
    mkdir -p $R/data/app/new $R/data/data/$P $R/data/user_de/0/$P; cp "$last" $R/data/app/new/base.apk
    chown $UIDN:$UIDN $R/data/data/$P $R/data/user_de/0/$P; chmod 700 $R/data/data/$P
    printf 'UIDN=%%s\nCODE=%%s\nSIG=%%s\nAPKS=/data/app/new/base.apk\n' $UIDN $CODE $SIG > $ST/apps/$P; echo Success ;;
  "pm grant") ;;
  "pm install-create") echo "Success: created install session [5]" ;;
  "pm install-write") for a; do last=$a; done; [ -f "$last" ] && mkdir -p $R/data/app/new && cp "$last" $R/data/app/new/$5 && echo Success ;;
  "pm install-commit") . $ST/installable; mkdir -p $R/data/data/$P $R/data/user_de/0/$P; chown $UIDN:$UIDN $R/data/data/$P $R/data/user_de/0/$P; chmod 700 $R/data/data/$P
    printf "UIDN=%%s\nCODE=%%s\nSIG=%%s\nAPKS='/data/app/new/base.apk /data/app/new/split_config.arm64_v8a.apk'\n" $UIDN $CODE $SIG > $ST/apps/$P; echo Success ;;
  "dumpsys power") echo "  mWakefulness=$(cat $ST/wake)" ;;
  "dumpsys battery") echo "  AC powered: $(cat $ST/power)" ;;
  "dumpsys audio") cat $ST/audio 2>/dev/null ;;
  "dumpsys activity") [ -f $ST/fgs-$3 ] && echo "    isForeground=true foregroundId=1" ;;
  "dumpsys package") f=$ST/apps/$2; [ -f $f ] || exit 0; . $f
    echo "Packages:"; echo "  Package [$2] (abc):"; echo "    userId=$UIDN"; [ -z "$SHARED" ] || echo "    sharedUser=SharedUserSetting{1 $SHARED/$UIDN}"; echo "    versionCode=$CODE minSdk=30 targetSdk=33"; echo "    versionName=1.$CODE"
    echo "    signatures=PackageSignatures{aa version:3, signatures:[$SIG], past signatures:[]}"
    echo "    installerPackageName=com.store.app"; echo "    User 0: ceDataInode=1 installed=true"; echo "      runtime permissions:"
    echo "        android.permission.CAMERA: granted=true, flags=[ ]"; echo "        android.permission.RECORD_AUDIO: granted=false, flags=[ ]"
    echo; echo "Queries:" ;;
  "am force-stop") for a; do last=$a; done; . $ST/apps/$last; for q in $R/proc/[0-9]*; do [ "$(stat -c %%u $q 2>/dev/null)" = "$UIDN" ] && kill -9 ${q##*/}; done; rm -f $ST/none ;;
  "settings list") cat $ST/settings-$2 2>/dev/null ;;
  "settings get") v=$(sed -n "s/^$3=//p" $ST/settings-$2); echo "${v:-null}" ;;
  "settings put") grep -v "^$3=" $ST/settings-$2 > $ST/settings.tmp; echo "$3=$4" >> $ST/settings.tmp; mv $ST/settings.tmp $ST/settings-$2
    # like the Thor: a new performance mode picks its own fan mode a moment later
    [ "$3" != performance_mode ] || (sleep 0.7; sed 's/^fan_mode=.*/fan_mode=1/' $ST/settings-system > $ST/settings.fan; cat $ST/settings.fan > $ST/settings-system) > /dev/null 2>&1 & ;;
  "getprop persist.sys.timezone") echo America/New_York ;;
  "dumpsys deviceidle") echo "system,com.android.shell,2000"; echo "user,org.game.two,10102" ;;
  "cmd package") [ "$2" = resolve-activity ] && { echo "priority=0"; echo "org.game.two/.Home"; } ;;
  "cmd wifi") [ "$2" = add-network ] || exit 0; shift 2; for a; do printf '<%%s>' "$a"; done >> $ST/nets; echo >> $ST/nets; case $1 in Refused) echo "Save failed" ;; *) echo "Save successful" ;; esac ;;
  "cmd appops") [ "$2" = get ] && [ "$4" = MANAGE_EXTERNAL_STORAGE ] && echo "Uid mode: MANAGE_EXTERNAL_STORAGE: allow" ;;
esac
exit 0
'''


def app(pkg, uid, code=1, sig="s1", system=False, apks=None, shared=False):
    apks = apks or ["/data/app/%s/base.apk" % pkg]
    for a in apks:
        put(R + a, ("installer of %s %s %d" % (pkg, a, code)).encode() * 1000, 1000, 0o644)
    put(ST + "/apps/" + pkg, "UIDN=%d\nCODE=%d\nSIG=%s\nAPKS='%s'\nSYSTEM=%s\nSHARED=%s\n" % (uid, code, sig, " ".join(apks), "1" if system else "", shared or ""))
    for d in ("/data/data/", "/data/user_de/0/"):
        os.makedirs(R + d + pkg, exist_ok=True)
        os.chown(R + d + pkg, uid, uid)
        os.chmod(R + d + pkg, 0o700)


def setup():
    shutil.rmtree(T, ignore_errors=True)
    for d in (R + "/proc", R + "/sys/power", R + "/data/local/tmp", R + "/data/media/0/Android/data", R + "/data/media/0/Android/obb", BIN, ST + "/apps", CARD, B, R + "/proc/sys/vm"):
        os.makedirs(d)
    os.chmod(T, 0o755)
    tools = subprocess.check_output([TOYBOX], text=True).split()
    for t in tools:
        os.symlink(TOYBOX, BIN + "/" + t)
    for t in ("tr", "chcon"):       # in Android's toybox, but not in every Linux build of it
        if t not in tools and shutil.which(t):
            os.symlink(shutil.which(t), BIN + "/" + t)
    for t in ("awk", "sh"):
        if os.path.lexists(BIN + "/" + t):
            os.unlink(BIN + "/" + t)
    os.symlink(shutil.which("original-awk") or shutil.which("mawk") or shutil.which("awk"), BIN + "/awk")
    os.symlink(MKSH, BIN + "/sh")
    for t in ("pm", "dumpsys", "am", "cmd", "chcon", "settings", "ime", "getprop"):
        if os.path.lexists(BIN + "/" + t):
            os.unlink(BIN + "/" + t)
        put(BIN + "/" + t, FAKE % {"ST": ST, "R": R}, mode=0o755)
    put(ST + "/wake", "Asleep")
    put(ST + "/power", "true")
    shutil.copy(HERE + "/../app/thor-backup.sh", B + "/thor-backup.sh")
    os.chown(B, 10050, 10050)
    put(B + "/config", "auto 1\nskip com.skip.me\n", 10050)
    put(R + "/proc/mounts", "/dev/x %s exfat rw 0 0\n" % CARD)
    app("com.romtools.thor", 10050)
    app("com.skip.me", 10051)
    app("com.android.thing", 1000, system=True)
    # a game with awkward names, links, a hard link, a socket, an empty folder
    app("org.game.one", 10101, 5, apks=["/data/app/one/base.apk", "/data/app/one/split_config.arm64_v8a.apk"])
    d = R + "/data/data/org.game.one"
    put(d + "/files/save.dat", os.urandom(300000), 10101, mtime=1700000000)
    put(d + "/files/it's a [name] * with $odd \"bits\" ü.txt", b"odd", 10101, 0o640)
    put(d + "/files/" + "long" * 50 + "/" + "name" * 45, b"long", 10101)
    put(d + "/-dash", b"dash", 10101)
    put(d + "/cache/junk", b"j" * 5000, 10101)
    put(d + "/.romtools-x/zz", b"no", 10101)
    os.link(d + "/files/save.dat", d + "/files/same.dat")
    os.symlink("save.dat", d + "/files/link")
    os.makedirs(d + "/empty dir")
    subprocess.check_call([sys.executable, "-c", "import socket,sys;s=socket.socket(socket.AF_UNIX);s.bind(sys.argv[1])", d + "/files/sock"])
    for dp, dn, fn in os.walk(d):
        for n in dn + fn:
            os.lchown(os.path.join(dp, n), 10101, 10101)
    put(R + "/data/user_de/0/org.game.one/de.txt", b"de", 10101)
    put(R + "/data/media/0/Android/data/org.game.one/files/world/level.bin", os.urandom(2000000), 10101)
    put(R + "/data/media/0/Android/obb/org.game.one/cache/main.obb", b"o" * 70000, 10101)
    app("org.game.two", 10102, 1)
    put(R + "/data/data/org.game.two/shared_prefs/p.xml", b"<a/>", 10102)
    # Wi-Fi and settings
    def net(ssid, psk, types, extra=""):
        sp = "".join('<SecurityParams>\n<int name="SecurityType" value="%d" />\n<boolean name="SaeIsH2eOnlyMode" value="false" />\n<boolean name="IsAddedByAutoUpgrade" value="%s" />\n</SecurityParams>\n' % t for t in types)
        return ('<Network>\n<WifiConfiguration>\n<string name="ConfigKey">x</string>\n<string name="SSID">%s</string>\n%s<boolean name="HiddenSSID" value="%s" />\n<int name="MeteredOverride" value="0" />\n'
                '<int name="MacRandomizationSetting" value="3" />\n<boolean name="AutoJoinEnabled" value="true" />\n<SecurityParamsList>\n%s</SecurityParamsList>\n</WifiConfiguration>\n'
                '<NetworkStatus>\n<string name="SelectionStatus">x</string>\n</NetworkStatus>\n</Network>\n') % (ssid, '<string name="PreSharedKey">%s</string>\n' % psk if psk else '<null name="PreSharedKey" />\n', "true" if extra == "hidden" else "false", sp)
    put(R + "/data/misc/apexdata/com.android.wifi/WifiConfigStore.xml", '<?xml version="1.0"?>\n<WifiConfigStoreData>\n<NetworkList>\n'
        + net("&quot;Bob&apos;s &amp; Net | 5G&quot;", "&quot;p$a`s\\s &lt;1&gt; | -x&quot;", [(2, "false"), (4, "true")]) + net("&quot;Cafe&quot;", "", [(0, "false"), (6, "true")])
        + net("c3a9", "&quot;hexname1&quot;", [(4, "false")], "hidden") + net("&quot;Work&quot;", "", [(3, "false")]) + "</NetworkList>\n</WifiConfigStoreData>\n", 1010)
    put(ST + "/settings-system", "fan_mode=4\njoystick_light_enabled=1,1\nboot_thing=7\nperformance_mode=2\nscreen_brightness=57\nbad_key=a=b\n")
    put(ST + "/settings-secure", "android_id=abc\nnavigation_mode=2\nui_night_mode=2\nenabled_accessibility_services=org.game.two/.Svc:com.not.there/.Svc\ndefault_input_method=org.game.two/.Ime\nenabled_input_methods=org.game.two/.Ime;1:com.not.there/.Ime\n")
    put(ST + "/settings-global", "side_button=1\nadb_enabled=1\nwifi_on=0\nboot_count=9\n")
    app("com.odin.mapping", 1000, 3, system=True)
    put(R + "/data/user_de/0/com.odin.mapping/shared_prefs/map.xml", b"<buttons/>", 1000)
    put(R + "/data/user_de/0/com.odin.mapping/databases/m.db", b"db1", 1000)
    put(R + "/data/user_de/0/com.odin.mapping/keep/k", b"k", 1000)
    # saves in shared storage
    I = R + "/data/media/0"
    put(I + "/RetroArch/saves/mGBA/Zelda.srm", b"srm1", 1023, 0o660)
    put(I + "/RetroArch/system/bios.bin", b"no save", 1023)
    put(I + "/ROMs/switch/game.nsp", b"rom", 1023)
    put(I + "/DCIM/saves/x.sav", b"photo", 1023)
    put(CARD + "/ROMs/nds/Game Saves/Mario Kart.sav", b"nds", 0)
    put(CARD + "/Azahar/sdmc/Nintendo 3DS/0/0/title/00040000/0001/data/00000001/main", b"3ds", 0)
    put(CARD + "/Azahar/sdmc/Nintendo 3DS/0/0/title/00040000/0001/content/big.app", b"game", 0)
    put(CARD + "/ROMs/gc/Metroid.rvz", b"rom", 0)


ENV = {"PATH": BIN, "ROMTOOLS_TEST_ROOT": R}


def start(*a):
    return subprocess.Popen([MKSH, B + "/thor-backup.sh"] + list(a), env=ENV, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)


def run(*a, timeout=120):
    p = start(*a)
    out = p.communicate(timeout=timeout)[0]
    if out.strip():
        print("    output:", out.strip()[:600])
    return out


def val(name, key):
    for l in get(B + "/" + name).splitlines():
        if l.startswith(key + " "):
            return l[len(key) + 1:]
    return ""


def proc(uid):
    """a running app: a process that counts, so a pause shows"""
    p = subprocess.Popen([sys.executable, "-c", "import time\nwhile 1: time.sleep(.05)"], user=uid, group=uid)
    os.symlink("/proc/%d" % p.pid, R + "/proc/%d" % p.pid)
    procs.append(p)
    # stat -c %u must see the process folder's owner, not the link's: a real folder with that owner
    os.unlink(R + "/proc/%d" % p.pid)
    os.makedirs(R + "/proc/%d" % p.pid)
    os.chown(R + "/proc/%d" % p.pid, uid, uid)
    return p


def state(p):
    return open("/proc/%d/stat" % p.pid).read().rsplit(")", 1)[1].split()[0]


try:
    print("== backing up on a stand-in Thor (%s)" % subprocess.check_output([TOYBOX, "--version"], text=True).strip())
    setup()
    one, two = proc(10101), proc(10102)
    put(ST + "/wake", "Awake")
    run("auto")
    check("automatic run does nothing while the screen is on", not os.path.exists(STORE + "/Apps/org.game.one"))
    put(ST + "/wake", "Asleep"); put(ST + "/power", "false")
    run("auto")
    check("automatic run does nothing without the charger", not os.path.exists(STORE + "/Apps/org.game.one"))
    put(ST + "/power", "true")
    run("auto")
    A = STORE + "/Apps/"
    check("both games, the shared saves and the settings are backed up", sorted(os.listdir(A)) == ["org.game.one", "org.game.two", "romtools.saves", "romtools.system"], sorted(os.listdir(A)))
    check("result is reported", (val("last", "saved"), val("last", "failed"), val("last", "why")) == ("4", "0", "done"), get(B + "/last") + get(B + "/problems"))
    check("the app can read the reports", os.stat(B + "/last").st_uid == 10050 and os.stat(B + "/list").st_uid == 10050)
    check("list names them with size and version", "app org.game.one|" in get(B + "/list") and "|1.5|" in get(B + "/list"), get(B + "/list"))
    check("both installer files are kept", os.path.exists(A + "org.game.one/base.apk") and os.path.exists(A + "org.game.one/split_config.arm64_v8a.apk"))
    names = subprocess.check_output(["tar", "-tf", A + "org.game.one/ce.tar"], text=True)
    check("cache, sockets and leftovers are left out", "junk" not in names and "sock" not in names and "romtools" not in names, names)
    sv = subprocess.check_output(["tar", "-tf", A + "romtools.saves/int.tar"], text=True) + subprocess.check_output(["tar", "-tf", A + "romtools.saves/sd.tar"], text=True)
    check("shared saves: the saves and nothing else", sorted(sv.split("\n")) == sorted(["./RetroArch/saves/mGBA/Zelda.srm", "./ROMs/nds/Game Saves/Mario Kart.sav", "./Azahar/sdmc/Nintendo 3DS/0/0/title/00040000/0001/data/00000001/main", "", ]), sv)
    check("no app was closed", "force-stop" not in get(ST + "/calls") and one.poll() is None)
    check("no app is left paused", state(one) != "T" and state(two) != "T", state(one))
    check("status ends idle", val("status", "state") == "idle")
    check("nothing is locked", not os.path.exists(B + "/work/lock"))
    t0 = os.stat(A + "org.game.one/app.txt").st_mtime
    run("auto")
    check("no second full run within 6 hours", val("last", "saved") == "4")
    run("now")
    check("unchanged apps are not copied again", (val("last", "saved"), val("last", "same")) == ("0", "4") and os.stat(A + "org.game.one/app.txt").st_mtime == t0, get(B + "/last"))

    print("== changes and older versions")
    D = R + "/data/data/org.game.one"
    v1 = tree(D)
    time.sleep(1.1)
    put(D + "/files/save.dat", os.urandom(310000), 10101)
    run("now")
    check("only the changed app is copied", (val("last", "saved"), val("last", "same")) == ("1", "3"), get(B + "/last"))
    old = os.listdir(STORE + "/Older/org.game.one")
    check("the earlier version is kept", len(old) == 1, old)
    v2 = tree(D)
    time.sleep(1.1)
    ino = os.stat(A + "org.game.one/base.apk").st_ino
    put(D + "/files/save.dat", os.urandom(320000), 10101)
    run("now")
    check("a second change the same day replaces the newest one", os.listdir(STORE + "/Older/org.game.one") == old)
    check("unchanged parts are reused, not copied", os.stat(A + "org.game.one/base.apk").st_ino == ino)
    v3 = tree(D)
    for n in range(5):   # five more days
        for f in ("app.txt",):
            s = int(time.time()) - 86400 * (6 - n)
        os.utime(A + "org.game.one/app.txt", (s + 200000 * 0, s))
        olds = sorted(os.listdir(STORE + "/Older/org.game.one"), key=int)
        for i, o in enumerate(olds):
            new = str(s - 86400 * (len(olds) - i))
            if o != new:
                os.rename(STORE + "/Older/org.game.one/" + o, STORE + "/Older/org.game.one/" + new)
        time.sleep(1.05)
        put(D + "/files/day", b"%d" % n, 10101)
        run("now")
    olds = sorted(os.listdir(STORE + "/Older/org.game.one"), key=int)
    check("at most three older versions", len(olds) == 3, olds)

    print("== restore")
    want = tree(D)
    wext = tree(R + "/data/media/0/Android/data/org.game.one")
    shutil.rmtree(D + "/files"); put(D + "/files/new", b"new", 10101)
    os.unlink(R + "/data/media/0/Android/data/org.game.one/files/world/level.bin")
    run("restore", "org.game.one")
    got = tree(D)
    want = {k: v for k, v in want.items() if not k.startswith(".romtools") and "sock" not in k}
    got = {k: v for k, v in got.items() if not k.startswith(".romtools-x")}
    check("restore gives back every file, owner, mode and time", got == want, [k for k in set(want) | set(got) if want.get(k) != got.get(k)][:5])
    ge = tree(R + "/data/media/0/Android/data/org.game.one")
    check("Android/data comes back too", {k: v[0] for k, v in ge.items()} == {k: v[0] for k, v in wext.items()})
    check("hard links are still one file", os.stat(D + "/files/save.dat").st_ino != 0 and os.path.islink(D + "/files/link"))
    check("restore closes the app", "am force-stop --user 0 org.game.one" in get(ST + "/calls") and one.wait(5) is not None)
    check("permissions are given back", "pm grant org.game.one android.permission.CAMERA" in get(ST + "/calls") and "RECORD_AUDIO" not in get(ST + "/calls") and "cmd appops set --uid org.game.one MANAGE_EXTERNAL_STORAGE allow" in get(ST + "/calls"))
    check("restore reports success", val("last", "saved") == "1" and val("last", "failed") == "0", get(B + "/last"))
    run("restore", "org.game.one", olds[-1])
    check("an older version can be restored", get(D + "/files/day") == "3", get(D + "/files/day") + get(B + "/last"))
    before = tree(D)
    f = A + "org.game.one/ce.tar"
    raw = bytearray(open(f, "rb").read()); raw[5000] ^= 1; open(f, "wb").write(raw)
    run("restore", "org.game.one")
    check("a damaged backup is refused and nothing changes", tree(D) == before and "damaged" in val("last", "text"), get(B + "/last"))
    raw[5000] ^= 1; open(f, "wb").write(raw)
    # not installed any more
    put(ST + "/installable", "P=org.game.two\nUIDN=10177\nCODE=1\nSIG=s1\n")
    os.unlink(ST + "/apps/org.game.two"); shutil.rmtree(R + "/data/data/org.game.two"); shutil.rmtree(R + "/data/user_de/0/org.game.two")
    run("restore", "org.game.two")
    p = R + "/data/data/org.game.two/shared_prefs/p.xml"
    check("a removed app is installed again, with its data under its new user", get(p) == "<a/>" and os.stat(p).st_uid == 10177, get(B + "/last"))
    put(ST + "/apps/org.game.two", get(ST + "/apps/org.game.two").replace("SIG=s1", "SIG=other"))
    run("restore", "org.game.two")
    check("an app from another source is refused", "another source" in val("last", "text"), get(B + "/last"))
    put(ST + "/apps/org.game.two", get(ST + "/apps/org.game.two").replace("SIG=other", "SIG=s1"))
    s1 = R + "/data/media/0/RetroArch/saves/mGBA/Zelda.srm"
    put(s1, b"newer!", 1023, 0o660); os.unlink(CARD + "/ROMs/nds/Game Saves/Mario Kart.sav")
    run("restore", "romtools.saves")
    check("shared saves come back", get(s1) == "srm1" and get(CARD + "/ROMs/nds/Game Saves/Mario Kart.sav") == "nds" and os.stat(s1).st_uid == 1023, get(B + "/last"))
    o = os.listdir(STORE + "/Older/romtools.saves")
    check("and the replaced saves are kept", len(o) == 1 and b"newer!" in open(STORE + "/Older/romtools.saves/" + o[0] + "/int.tar", "rb").read(), o)

    print("== Wi-Fi and settings")
    yt = A + "romtools.system/sys.tar"
    def member(n): return subprocess.check_output(["tar", "-xOf", yt, n], text=True)
    check("the tar holds the networks, the settings and AYN's button setup", "./ayn/com.odin.mapping/de/databases/m.db" in subprocess.check_output(["tar", "-tf", yt], text=True) and len(member("./wifi.txt").splitlines()) == 4)
    check("only listed settings are kept for putting back", member("./system.txt") == "fan_mode=4\njoystick_light_enabled=1,1\nperformance_mode=2\nscreen_brightness=57\n" and member("./global.txt") == "side_button=1\n" and "android_id" not in member("./secure.txt"), member("./system.txt"))
    check("no password stays in the app's folder", not os.path.exists(B + "/work/sys") and not os.path.exists(B + "/work/put"))
    put(ST + "/settings-global", get(ST + "/settings-global").replace("boot_count=9", "boot_count=10"))
    t0 = os.stat(yt).st_mtime
    run("now", "romtools.system")
    check("a counter that changed is no reason to copy again", os.stat(yt).st_mtime == t0 and val("last", "same") == "1", get(B + "/last"))
    def reset_settings():
        put(ST + "/settings-system", "fan_mode=1\nscreen_brightness=200\n"); put(ST + "/settings-secure", "android_id=new\nenabled_accessibility_services=com.other/.S\n"); put(ST + "/settings-global", "wifi_on=0\n")
        put(R + "/data/user_de/0/com.odin.mapping/shared_prefs/map.xml", b"<new/>", 1000); put(R + "/data/user_de/0/com.odin.mapping/shared_prefs/extra.xml", b"x", 1000)
        for f in ("nets", "calls"):
            os.path.exists(ST + "/" + f) and os.unlink(ST + "/" + f)
    reset_settings()
    # AYN's app keeps running when it is asked to close, and writes what it remembers; another system program is not ours
    def prog(name, code):
        q = subprocess.Popen([name, "-c", code], executable=sys.executable, user=1000, group=1000)
        put(R + "/proc/%d/cmdline" % q.pid, (name + "\0-c\0").encode(), 1000, 0o644)
        os.chown(R + "/proc/%d" % q.pid, 1000, 1000)
        return q
    stub = prog("com.odin.mapping", "import time\nwhile 1:\n  time.sleep(.02)\n  try: open(%r,'w').write('<memory/>')\n  except OSError: pass" % (R + "/data/user_de/0/com.odin.mapping/shared_prefs/map.xml"))
    other = prog("system_server", "import time\nwhile 1: time.sleep(.05)")
    run("restore", "romtools.system")
    check("AYN's app is ended before it can write its old setup back", stub.poll() is not None and get(R + "/data/user_de/0/com.odin.mapping/shared_prefs/map.xml") == "<buttons/>")
    check("other system programs run on", other.poll() is None and state(other) != "T")
    if stub.poll() is None:
        stub.kill()
    other.kill(); stub.wait(); other.wait()
    shutil.rmtree(R + "/proc/%d" % stub.pid); shutil.rmtree(R + "/proc/%d" % other.pid)
    check("settings come back", "fan_mode=4" in get(ST + "/settings-system") and "screen_brightness=57" in get(ST + "/settings-system") and "side_button=1" in get(ST + "/settings-global"), get(B + "/last"))
    check("ids and debugging switches do not", "android_id=new" in get(ST + "/settings-secure") and "adb_enabled" not in get(ST + "/settings-global") and "boot" not in get(ST + "/settings-global") + get(ST + "/settings-system"))
    check("accessibility: added to what is on, only for apps that are there", "enabled_accessibility_services=com.other/.S:org.game.two/.Svc\n" in get(ST + "/settings-secure"), get(ST + "/settings-secure"))
    nets = get(ST + "/nets")
    check("Wi-Fi networks come back with odd names and passwords", sorted(nets.splitlines()) == sorted(["<Bob's & Net | 5G><wpa2><p$a`s\\s <1> | -x>", "<Cafe><open>", "<c3a9><wpa3><hexname1><-x><-h>"]), nets)
    check("a work network is reported, not guessed", "1 Wi-Fi network(s) have to be set up by hand" in val("last", "text") and val("last", "saved") == "1", get(B + "/last"))
    calls = get(ST + "/calls")
    check("Wi-Fi is switched off again when it was off", "cmd wifi set-wifi-enabled disabled" in calls)
    check("home app, keyboard, time zone, gestures, dark mode, battery", all(x in calls for x in ("cmd package set-home-activity org.game.two/.Home", "ime enable org.game.two/.Ime", "ime set org.game.two/.Ime", "cmd alarm set-timezone America/New_York", "navbar.gestural", "cmd uimode night yes", "deviceidle whitelist +org.game.two")) and "ime enable com.not.there" not in calls, calls)
    M = R + "/data/user_de/0/com.odin.mapping"
    check("button setup is back, with owner, and other data stays", get(M + "/shared_prefs/map.xml") == "<buttons/>" and not os.path.exists(M + "/shared_prefs/extra.xml") and get(M + "/keep/k") == "k" and os.stat(M + "/shared_prefs/map.xml").st_uid == 1000 and sorted(os.listdir(M)) == ["databases", "keep", "shared_prefs"], os.listdir(M))
    o = os.listdir(STORE + "/Older/romtools.system")
    check("the settings from before the restore are kept", len(o) == 1 and "fan_mode=1" in subprocess.check_output(["tar", "-xOf", STORE + "/Older/romtools.system/" + o[0] + "/sys.tar", "./system.txt"], text=True))
    put(ST + "/apps/com.odin.mapping", get(ST + "/apps/com.odin.mapping").replace("CODE=3", "CODE=4")); reset_settings()
    run("restore", "romtools.system")
    check("another version of AYN's app keeps its own setup", get(M + "/shared_prefs/map.xml") == "<new/>" and "version differs" in val("last", "text"), get(B + "/last"))
    app("org.fire.fox", 10190, shared="org.fire.sharedID"); put(R + "/data/data/org.fire.fox/files/p", b"tabs", 10190)
    run("now", "org.fire.fox")
    check("an app alone in a shared user is backed up", os.path.exists(A + "org.fire.fox/ce.tar"), get(B + "/last"))
    app("org.fire.two", 10190, shared="org.fire.sharedID")
    run("restore", "org.fire.fox")
    check("but not when another app uses the same user", "shares its data" in val("last", "text"), get(B + "/last"))

    print("== everything after a reset")
    os.unlink(ST + "/apps/org.fire.two"); shutil.rmtree(R + "/data/data/org.fire.two"); shutil.rmtree(R + "/data/user_de/0/org.fire.two")
    for g in ("org.game.one", "org.fire.fox"):
        os.unlink(ST + "/apps/" + g); shutil.rmtree(R + "/data/data/" + g); shutil.rmtree(R + "/data/user_de/0/" + g)
    put(ST + "/installable", "P=org.fire.fox\nUIDN=10190\nCODE=1\nSIG=s1\n")
    reset_settings()
    whole1 = A + "org.game.one"; shutil.move(whole1, T + "/gone1")      # one thing at a time: the stand-in installer knows one app
    run("restoreall", "missing")
    check("only what is missing: the app is back, the settings are left alone", get(R + "/data/data/org.fire.fox/files/p") == "tabs" and "fan_mode=1" in get(ST + "/settings-system") and val("last", "saved") == "1", get(B + "/last"))
    # from the PC
    P = CARD + "/romtools-restore"
    os.makedirs(P + "/Apps"); os.makedirs(P + "/Older/org.game.one"); shutil.move(T + "/gone1", P + "/Apps/org.game.one")
    shutil.copytree(A + "romtools.saves", P + "/Apps/romtools.saves")
    shutil.copytree(P + "/Apps/org.game.one", P + "/Apps/org.game.half~new")
    shutil.copytree(P + "/Apps/org.game.one", P + "/Older/org.game.one/1600000000")
    run("list")
    check("backups from the PC are taken over when whole", os.path.exists(A + "org.game.one/ce.tar") and os.path.exists(STORE + "/Older/org.game.one/1600000000/ce.tar") and "app org.game.one|" in get(B + "/list"))
    check("not newer or not whole ones stay where they are", sorted(os.listdir(P + "/Apps")) == ["org.game.half~new", "romtools.saves"], os.listdir(P + "/Apps"))
    shutil.rmtree(P); shutil.rmtree(STORE + "/Older/org.game.one/1600000000")
    put(ST + "/installable", "P=org.game.one\nUIDN=10101\nCODE=5\nSIG=s1\n"); reset_settings()
    put(s1, b"newer!", 1023, 0o660)
    run("restoreall")
    check("everything: apps, saves and settings", val("last", "saved") == "5" and val("last", "failed") == "0" and get(R + "/data/data/org.game.one/files/day") and get(s1) == "srm1" and "fan_mode=4" in get(ST + "/settings-system"), get(B + "/last") + get(B + "/problems"))
    c = get(ST + "/calls")
    check("the settings come last", c.rindex("pm install") < c.index("settings put"))
    for g in ("org.fire.fox",):
        run("forget", g); os.unlink(ST + "/apps/" + g); shutil.rmtree(R + "/data/data/" + g); shutil.rmtree(R + "/data/user_de/0/" + g)
    os.unlink(ST + "/apps/com.odin.mapping"); shutil.rmtree(M); shutil.rmtree(R + "/data/data/com.odin.mapping")
    run("now")

    print("== interruptions and refusals")
    # the program being stopped can end while its name is read: that read fails. A folder as "cmdline" fails the same way
    src = get(HERE + "/../app/thor-backup.sh")
    fn = src[src.index("stop_source() {"):]
    fn = fn[:fn.index("\n}\n") + 3]
    os.makedirs(T + "/gone/proc/4194999/cmdline")
    put(T + "/gone/src", "4194999")
    put(T + "/gone/t.sh", "W=%s/gone\n%sstop_source\n" % (T, fn.replace("/proc/", T + "/gone/proc/")))
    s = subprocess.Popen([MKSH, T + "/gone/t.sh"], env={"PATH": BIN}, start_new_session=True)
    try:
        s.wait(5)
    except subprocess.TimeoutExpired:
        os.killpg(s.pid, signal.SIGKILL); s.wait()
    check("a program that ends while it is being stopped does not hang the run", s.returncode >= 0 and not os.path.exists(T + "/gone/src"), s.returncode)
    big = R + "/data/data/org.game.two/big"
    put(big, os.urandom(1 << 20) * 400, 10177)
    keep = sorted(os.listdir(A + "org.game.two"))
    two2 = proc(10177)
    def copying():
        return subprocess.run(["pgrep", "-af", A + "org.game.two~new|" + R + "/data/app"], capture_output=True, text=True).stdout
    def paused_copy():
        for _ in range(600):
            if os.path.exists(A + "org.game.two~new/ce.tar") and state(two2) == "T":
                return True
            time.sleep(0.02)
        return False
    os.path.exists(B + "/complete") and os.unlink(B + "/complete")
    p = start("auto"); ok = paused_copy()
    put(ST + "/wake", "Awake"); t = time.time(); p.wait(20)
    check("the app is paused while it is copied", ok)
    check("waking the Thor stops the run and the app goes on", state(two2) != "T" and time.time() - t < 5 and val("last", "why") == "awake", (time.time() - t, get(B + "/last")))
    check("the previous backup is untouched", sorted(os.listdir(A + "org.game.two")) == keep and not os.path.exists(A + "org.game.two~new"))
    check("the page hears of it: a list, and nothing left running", "app org.game.one|" in get(B + "/list") and val("status", "state") == "idle" and not copying(), copying())
    put(ST + "/wake", "Asleep")
    bad = []
    for n in range(12):     # stopped at any moment: cleaned up and reported every time
        os.path.exists(B + "/last") and os.unlink(B + "/last")
        put(ST + "/wake", "Asleep")
        p = start("auto"); paused_copy(); time.sleep(0.11 * n)
        put(ST + "/wake", "Awake"); t = time.time(); p.wait(30)
        if val("last", "why") != "awake" or os.path.exists(A + "org.game.two~new") or copying() or state(two2) == "T" or time.time() - t > 6:
            bad.append((n, time.time() - t, get(B + "/last"), copying()))
    check("stopping works every time (12 tries)", not bad, bad)
    put(ST + "/wake", "Asleep")
    for sig in (signal.SIGTERM, signal.SIGHUP):
        os.path.exists(B + "/last") and os.unlink(B + "/last")
        p = start("auto"); paused_copy(); p.send_signal(sig); p.wait(30)
        check("signal %d: cleaned up and reported too" % sig, val("last", "why") == "cut" and not os.path.exists(A + "org.game.two~new") and not copying() and state(two2) != "T" and val("status", "state") == "idle", get(B + "/last"))
    p = start("now", "org.game.two"); ok = paused_copy()
    p.send_signal(signal.SIGKILL); p.wait()
    was = state(two2)
    run("list")
    check("after a killed run the next start un-pauses the app", ok and was == "T" and state(two2) != "T", (ok, was, state(two2)))
    time.sleep(0.5)
    check("and ends the copy that was still going", not copying(), copying())
    p = start("now", "org.game.two"); paused_copy(); put(B + "/stop", b""); p.wait(20)
    check("Stop works", val("last", "why") == "stopped" and state(two2) != "T", get(B + "/last"))
    run("auto")
    check("the next automatic run finishes the job", val("last", "saved") == "1" and os.path.getsize(A + "org.game.two/ce.tar") > 400 << 20, get(B + "/last") + get(B + "/problems"))
    # an app over 1 GB waits until the others are done (org.game.a would be first by name)
    app("org.game.a", 10180); huge = R + "/data/data/org.game.a/huge"
    put(huge, b"", 10180); os.truncate(huge, 1100 << 20)
    put(R + "/data/data/org.game.one/files/day", b"order", 10101)
    p = start("now"); seen = []
    while p.poll() is None:
        k = (val("status", "pkg"), val("status", "index"), val("status", "count"))
        if val("status", "phase") == "copy" and k not in seen:
            seen.append(k)
        time.sleep(0.02)
    check("big apps are backed up after the small ones", [k[0] for k in seen][-2:] == ["org.game.one", "org.game.a"] and seen[-1][1] == seen[-1][2] and os.path.exists(A + "org.game.a/app.txt"), seen)
    run("forget", "org.game.a"); os.unlink(ST + "/apps/org.game.a"); shutil.rmtree(R + "/data/data/org.game.a")
    os.unlink(big)
    run("now")
    check("a much smaller app does not replace its backup", os.path.getsize(A + "org.game.two/ce.tar") > 400 << 20 and "org.game.two" in get(B + "/problems"), get(B + "/problems"))
    run("now", "org.game.two")
    check("unless asked for that app", os.path.getsize(A + "org.game.two/ce.tar") < 1 << 20 and "org.game.two" not in get(B + "/problems"))
    os.unlink(B + "/complete")
    put(ST + "/audio", "  AudioPlaybackConfiguration piid:7 u/pid:10177/99 state:started attr\n")
    put(R + "/data/data/org.game.two/shared_prefs/p.xml", b"<b/>", 10177)
    run("auto")
    check("an app that plays sound is left for later", val("last", "later") == "1" and val("last", "saved") == "0", get(B + "/last"))
    # cut off between "ready" and the swap
    os.rename(A + "org.game.two", A + "org.game.two~new")
    os.makedirs(A + "org.game.two"); os.rename(A + "org.game.two~new/base.apk", A + "org.game.two/base.apk"); put(A + "org.game.two~new/ready", "-\nbase.apk\n")
    run("now")
    check("a run cut off at the very end is completed", os.path.exists(A + "org.game.two/base.apk") and os.path.exists(A + "org.game.two/ce.tar") and not os.path.exists(A + "org.game.two~new"))
    # restore cut off halfway: old files set aside
    D2 = R + "/data/data/org.game.two"
    have = tree(D2)
    os.makedirs(D2 + "/.romtools-old"); os.rename(D2 + "/shared_prefs", D2 + "/.romtools-old/shared_prefs"); put(D2 + "/.romtools-moved", b""); put(D2 + "/half", b"half", 10177)
    f = A + "org.game.two/app.txt"; txt = get(f)
    put(f, txt.replace("versionCode 1", "versionCode 1\nx"))
    run("restore", "org.game.two")
    check("a restore after a cut-off one works", get(D2 + "/shared_prefs/p.xml") == "<b/>" and not os.path.exists(D2 + "/half") and not os.path.exists(D2 + "/.romtools-old"), get(B + "/last"))
    run("forget", "org.game.two")
    check("backups can be deleted", not os.path.exists(A + "org.game.two") and "org.game.two" not in get(B + "/list"))
    for bad in ("../x", "a", "com.romtools.thor", ""):
        run("forget", bad)
    check("odd names are refused", os.path.exists(A + "org.game.one"))
    shutil.move(CARD, T + "/card")
    run("now")
    check("no card is reported", val("last", "text") == "nocard", get(B + "/last"))
    run("list")
    check("and the list says so", get(B + "/list").startswith("card none"))
    shutil.move(T + "/card", CARD)

    if len(sys.argv) > 3:
        print("== the app's side")
        app("org.game.two", 10177)
        put(R + "/data/data/org.game.two/shared_prefs/p.xml", b"<c/>", 10177)
        put(T + "/apps.txt", "org.game.one\tGame One\norg.game.two\tGame Two™\ncom.romtools.thor\tROM Tools\n")
        put(T + "/asroot", "#!/bin/sh\nexport PATH=%s ROMTOOLS_TEST_ROOT=%s\nexec %s -c \"$1\"\n" % (BIN, R, MKSH), mode=0o755)
        put(R + "/data/data/x", b"")
        env = dict(os.environ, ROMTOOLS_FAKE_APPS=T + "/apps.txt", ROMTOOLS_FAKE_ROOT=T + "/asroot", ASAN_OPTIONS="detect_leaks=0:abort_on_error=1")

        def press(*a):
            r = subprocess.run([sys.argv[3], T + "/app", "bkrun"] + list(a), env=env, capture_output=True, text=True, timeout=200)
            if r.returncode:
                print(r.stderr[-1500:])
            return r.stdout
        os.makedirs(T + "/app/storage/emulated/0/Download")
        out = press("list")
        check("it finds root, the card, the apps and the backups", "root 1 card 1 auto 0" in out and "org.game.one|Game One|1|" in out and "org.game.two|Game Two™|0|0|1|0|" in out and "com.romtools.thor|" not in out, out)
        out = press("off", "org.game.one")
        check("an app can be turned off", "skip org.game.one" in get(T + "/app/data/backup/config"), out)
        check("and the choice is remembered", "|1|1|" in [l for l in press("auto").splitlines() if l.startswith("org.game.one|")][0] and "auto 1" in get(T + "/app/data/backup/config") and "skip org.game.one" in get(T + "/app/data/backup/config"))
        out = press("now")
        check("Back up now backs up what changed", "last now saved 2" in out and "org.game.two|Game Two™|1|" in out and "log" in out and "Backup: 2 saved" in out, out)
        put(R + "/data/data/org.game.two/shared_prefs/p.xml", b"<d/>", 10177)
        out = press("restore", "org.game.two")
        check("Restore gives the data back and says so", get(R + "/data/data/org.game.two/shared_prefs/p.xml") == "<c/>" and "Restored Game Two™" in out, out)
        subprocess.run([sys.argv[3], T + "/app", "backups"], env=env, cwd=T, capture_output=True, timeout=200)
        check("the page and its dialogs draw", os.path.exists(T + "/bk_bottom_14_2.ppm"))
        check("and the Restore all dialog", os.path.exists(T + "/bk_bottom_15_1.ppm") and open(T + "/bk_bottom_15_1.ppm", "rb").read() != open(T + "/bk_bottom_page.ppm", "rb").read())
        out = press("restoreall", "missing")
        check("Restore all, only what is missing: nothing to do here", "last restoreall saved 0" in out and "failed 0" in out, out)
        out = press("forget", "org.game.two")
        check("Delete backups", "org.game.two|Game Two™|0|" in out and not os.path.exists(A + "org.game.two"), out)
finally:
    for p in procs:
        try:
            p.kill()
        except OSError:
            pass
shutil.rmtree(T, ignore_errors=True)
print("== %s" % ("backup script checks passed" if not failures else "FAILED: " + "; ".join(failures)))
sys.exit(1 if failures else 0)
