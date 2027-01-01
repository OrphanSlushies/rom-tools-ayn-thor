# ROM Tools for Android: backs up the Thor's apps, with their saves and private data, to the microSD card, and
# puts them back. Embedded in the app, written to its private folder and started as root through the Thor's own
# service (see plat_root in android_main.c).
#
#   thor-backup.sh auto            the automatic run: only while charging with the screen off, stops when that ends
#   thor-backup.sh now [package]   back up everything that changed, or one app
#   thor-backup.sh restore <package> [older]
#   thor-backup.sh restoreall [missing]      every backup, or only the apps that are not installed
#   thor-backup.sh forget <package>          delete its backups
#   thor-backup.sh list                      only refresh the list of backups
#
# It talks to the app through small files next to it: config (from the app), status, list, problems, last, stop.
# On the card: Android/data/com.romtools.backups (Android keeps other apps out of Android/data):
#   Apps/<package>/            the newest backup: the installer (.apk), one .tar per folder, app.txt
#   Older/<package>/<seconds>/ up to KEEP earlier ones of apps up to SMALL bytes
# ROM Tools for Windows puts backups from the PC in romtools-restore on the card (Apps/, Older/); they move here.
# The Apps folder has the same layout as the app backups of ROM Tools for Windows.
#
# While an app is copied its processes are paused (SIGSTOP), never closed, and go on right after. Restoring does
# close the app. Written for Android's sh (mksh) and toybox.
X=$ROMTOOLS_TEST_ROOT          # empty on the Thor; the tests run on a stand-in folder tree
B=${0%/*}
case $B in /*) ;; *) echo "start it by its full path"; exit 1 ;; esac
W=$B/work
ME=com.romtools.thor
SAVES=romtools.saves           # the game saves outside the apps' own folders, kept like an app
SYSTEM=romtools.system         # Wi-Fi networks, settings, default apps and the button setup, kept like an app
SMALL=1073741824               # also: bigger apps wait until the others are done
KEEP=3
umask 077
cd / || exit 1
MODE=$1; ONE=$2; WHICH=$3
mkdir -p $W || exit 1

# ---------------------------------------------------------------- one at a time
mine() { grep -q thor-backup /proc/$1/cmdline 2>/dev/null; }
if ! mkdir $W/lock 2>/dev/null; then
  p=$(cat $W/lock/pid 2>/dev/null)
  if [ -n "$p" ] && [ "$p" != $$ ] && mine "$p"; then exit 0; fi
  [ -n "$p" ] || { sleep 1; p=$(cat $W/lock/pid 2>/dev/null); [ -n "$p" ] && mine "$p" && exit 0; }
fi
echo $$ > $W/lock/pid

# ---------------------------------------------------------------- telling the app
OWNER=$(stat -c %u:%g $B)
give() { chown $OWNER "$1" 2>/dev/null; chmod 600 "$1"; mv -f "$1" "$2"; }
STATE=running; PKG=-; PHASE=start; INDEX=0; COUNT=0; DONE=0; TOTAL=0
status() {
  { echo "state $STATE"; echo "mode $MODE"; echo "time $(date +%s)"; echo "pkg $PKG"; echo "phase $PHASE"; echo "index $INDEX"; echo "count $COUNT"; echo "done $DONE"; echo "total $TOTAL"; } > $W/status.tmp
  give $W/status.tmp $B/status
}
problem() {   # $1 package, $2 text ("" = none any more)
  { [ -f $B/problems ] && awk -v p="$1" '$1 != p' $B/problems; [ -z "$2" ] || printf '%s %s %s\n' "$1" "$(date +%s)" "$(printf %s "$2" | tr '\n' ' ' | cut -c 1-240)"; } > $W/problems.tmp
  give $W/problems.tmp $B/problems
}

# ---------------------------------------------------------------- paused processes always go on again
uid_pids() { stat -c '%u %n' $X/proc/[0-9]* 2>/dev/null | awk -v u="$1" '$1 == u { sub(/.*\//, "", $2); print $2 }'; }
thaw() {
  local u p
  [ -f $W/frozen ] || return 0
  while read -r u p; do
    [ "$(stat -c %u $X/proc/$p 2>/dev/null)" = "$u" ] && kill -CONT $p 2>/dev/null
  done < $W/frozen
  rm -f $W/frozen
}
freeze() {   # $1 uid: every process of the app; a second look catches one that was just starting
  local turn new p
  for turn in 1 2 3; do
    new=0
    for p in $(uid_pids $1); do
      grep -q "^$1 $p\$" $W/frozen 2>/dev/null && continue
      echo "$1 $p" >> $W/frozen      # written down first, so it is undone even if this script is killed
      kill -STOP $p 2>/dev/null; new=1
    done
    [ $new = 0 ] && break
  done
}
STORE=; RUN=
finish() {
  trap - EXIT
  thaw
  stop_job
  # however it ended: no half copy stays on the card, and the app hears about it
  if [ -n "$RUN" ]; then
    case $PKG in -|'') ;; *) [ -f "$STORE/Apps/$PKG~new/ready" ] || rm -rf "$STORE/Apps/$PKG~new" ;; esac
    WHY=${WHY:-cut}; report "${ONE:+$ONE It was cut off}"; make_list
  fi
  echo romtools > $X/sys/power/wake_unlock 2>/dev/null
  STATE=idle; PKG=-; PHASE=-; status
  rm -rf "${W:?}/lock" "${B:?}/stop" "${W:?}/sys" "${W:?}/put"      # Wi-Fi passwords do not stay in the app's folder
  exit 0
}
trap finish EXIT
trap 'exit 1' INT TERM HUP
thaw            # left by a run that was cut off
rm -f $B/stop

# ---------------------------------------------------------------- when to stop
WHY=
awake() { dumpsys power 2>/dev/null | grep -q '^ *mWakefulness=Awake'; }
plugged() { dumpsys battery 2>/dev/null | grep -q 'powered: true'; }
TICK=0
go_on() {       # called about every second
  [ -z "$WHY" ] || return 1
  if [ -f $B/stop ]; then WHY=stopped; return 1; fi
  [ $MODE = auto ] || return 0
  if awake; then WHY=awake; return 1; fi
  TICK=$((TICK + 1))
  if [ $((TICK % 10)) = 0 ] && ! plugged; then WHY=unplugged; return 1; fi
  return 0
}
JOB=
# A copy is stopped at its source: only the program that reads the data is killed. The rest of the pipe then sees the
# end of its input and ends by itself. (Killing the shells of the job too made the Thor's sh run this script's own
# TERM trap now and then, or hang.) The source writes its process id to $W/src and becomes that program.
stop_source() {
  local p
  p=$(cat $W/src 2>/dev/null)
  [ -n "$p" ] || return 0
  # still the program that was started, not another one that got its number. Read with cat, never with tr itself: when
  # the program ends at that moment the read fails, and the Thor's tr (toybox 0.8.6) then repeats it for ever
  cat /proc/$p/cmdline 2>/dev/null | tr '\000' '\n' | grep -q -x -e tar -e cat -e sha256sum -e '.*/thor-backup\.sh' && kill -KILL $p 2>/dev/null
  rm -f $W/src
}
stop_job() {
  local n
  [ -n "$JOB" ] || return 0
  n=0
  while [ ! -f $W/ended ] && [ $n -lt 100 ]; do stop_source; sleep 0.1; n=$((n + 1)); done
  JOB=
}
stop_source      # left by a run that was killed
job_run() { ( "$@" ); echo $? > $W/ended.tmp; mv $W/ended.tmp $W/ended; }
guarded() {     # $1 = file that grows ("" = none); runs the rest, 99 when it had to stop
  local grows base n s rc
  grows=$1; shift
  base=$DONE
  rm -f $W/src $W/ended
  job_run "$@" &
  JOB=$!
  n=0
  while [ ! -f $W/ended ]; do
    kill -0 $JOB 2>/dev/null || [ -f $W/ended ] || break
    sleep 0.2; n=$((n + 1))
    [ $((n % 4)) = 0 ] || continue
    if ! go_on; then thaw; stop_job; return 99; fi
    if [ -n "$grows" ]; then s=$(stat -c %s "$grows" 2>/dev/null); DONE=$(awk -v a=$base -v b=${s:-0} 'BEGIN { printf "%.0f", a + b }'); fi
    status
  done
  wait $JOB
  JOB=
  rm -f $W/src
  rc=$(cat $W/ended 2>/dev/null)
  return ${rc:-1}
}

# ---------------------------------------------------------------- the card
find_card() {
  local d
  SD=
  for d in $X/mnt/media_rw/*-*; do [ -d "$d" ] && SD=$d && break; done
  [ -n "$SD" ] || return 1
  STORE=$SD/Android/data/com.romtools.backups
  mkdir -p $STORE/Apps $STORE/Older 2>/dev/null && touch $STORE/.nomedia 2>/dev/null
}
free_kb() { df -k "$1" 2>/dev/null | tail -n 1 | awk '{ for (i = NF; i > 0; i--) if ($i ~ /%$/) { print $(i - 1); exit } }'; }
fat32() { awk -v d="$SD" '$2 == d { t = $3 } END { exit t != "vfat" }' $X/proc/mounts 2>/dev/null; }

# ---------------------------------------------------------------- what Android says about an app (as in thor-helper.sh)
good_name() { case $1 in ''|.*|*..*|*[!A-Za-z0-9._]*) return 1 ;; *.*) return 0 ;; esac; return 1; }
root_of() {
  case $2 in
    ce)  echo "$X/data/data/$1" ;;
    de)  echo "$X/data/user_de/0/$1" ;;
    ext) echo "$X/data/media/0/Android/data/$1" ;;
    obb) echo "$X/data/media/0/Android/obb/$1" ;;
  esac
}
uid_of() { stat -c %u "$X/data/data/$1" 2>/dev/null; }
label_of() { ls -dZ "$1" 2>/dev/null | awk '{ for (i = 1; i <= NF; i++) if ($i ~ /^u:object_r:/) { print $i; exit } }'; }
stop_app() {   # $1 package, $2 uid
  local i
  am force-stop --user 0 "$1" > /dev/null 2>&1 || am force-stop "$1" > /dev/null 2>&1
  for i in 1 2 3 4 5 6 7 8 9 10; do [ -n "$(uid_pids $2)" ] || return 0; sleep 0.3; done
  return 1
}
dump() { dumpsys package "$1" 2>/dev/null | tr -d '\r' | awk -v p="$1" '
  !on { if (index($0, "  Package [" p "]") == 1) on = 1; next }
  NF { match($0, /^ */); if (RLENGTH < 4) exit }
  { print }' > $W/dump; [ -s $W/dump ]; }
field() { sed -n "s/^ *$1=\([^ ]*\).*/\1/p" $W/dump | head -n 1; }
signature() { awk '/^ +signatures=/ { i = index($0, " signatures:["); if (i) { s = substr($0, i + 13); sub(/\].*/, "", s); gsub(/ /, "", s); print s }; exit }' $W/dump; }
granted() {
  awk '/^ +User [0-9]+:/ { u = ($2 == "0:"); r = 0; next }
    u && /^ +runtime permissions:/ { r = 1; next }
    r && /^ +[A-Za-z0-9._]+: granted=/ { if ($2 ~ /^granted=true/) { sub(/:$/, "", $1); print $1 }; next }
    { r = 0 }' $W/dump
}
OPS="MANAGE_EXTERNAL_STORAGE REQUEST_INSTALL_PACKAGES SYSTEM_ALERT_WINDOW WRITE_SETTINGS GET_USAGE_STATS PICTURE_IN_PICTURE RUN_ANY_IN_BACKGROUND"
special() {
  local op
  for op in $OPS; do
    cmd appops get "$1" $op 2>/dev/null | tr -d '\r' | awk -v op=$op '
      { how = "op"; if (sub(/^ *Uid mode: */, "")) how = "uidop" }
      $1 == op ":" { m = $2; sub(/;.*/, "", m); if (m == "allow" || m == "ignore" || m == "deny") { print how, op, m; exit } }'
  done
}
shared_uid() {
  # (an app can name a shared user and still be the only one in it, like Firefox)
  [ "$(awk -v p="package:$1" -v u="uid:$2" '$1 != p { for (i = 2; i <= NF; i++) { split($i, a, ","); if (a[1] == u) n++ } } END { print n + 0 }' $W/uids)" != 0 ]
}

# ---------------------------------------------------------------- the files of one folder
tops() {
  local f
  for f in * .[!.]* ..?*; do
    [ -e "$f" ] || [ -L "$f" ] || continue
    case $f in .romtools-*) continue ;; cache) [ $1 = obb ] || continue ;; code_cache|lib) case $1 in ce|de) continue ;; esac ;; esac
    printf '%s\n' "./$f"
  done > $W/tops
  [ -s $W/tops ]
}
tally() {   # $1 kind; $W/names (NUL-separated, relative to the current folder) -> "root" and "once" lines
  local n o b h
  rm -f $W/unsure
  n=$(tr -cd '\000' < $W/names | wc -c | tr -d ' ')
  if [ "$n" != 0 ]; then xargs -0 -s 60000 stat -c '%h:%i:%s|%Y|%n' < $W/names > $W/links 2>/dev/null || touch $W/unsure; else : > $W/links; fi
  o=$(awk -F '[:|]' '$1 > 1 && seen[$2]++ { next } { s += $3 } END { printf "%.0f", s }' $W/links)
  sed 's/^[0-9]*:[0-9]*://' $W/links > $W/stats
  b=$(awk -F '|' '{ s += $1 } END { printf "%.0f", s }' $W/stats)
  h=$(LC_ALL=C sort $W/stats | sha256sum | cut -c 1-64)
  [ -f $W/unsure ] && h=-
  echo "root $1 $b $n $h"
  echo "once $1 $o"
}
measure() {   # $1 package, $2 kind
  local kind r
  kind=$2; r=$(root_of "$1" $2)
  [ -d "$r" ] && [ ! -L "$r" ] || return 0
  ( cd "$r" || { echo "root $kind unreadable"; exit; }
    tops $kind || exit 0
    set --
    while IFS= read -r f; do set -- "$@" "$f"; done < $W/tops
    find "$@" \( -type f -o -type l \) -print0 > $W/names 2>/dev/null
    tally $kind )
}

# ---------------------------------------------------------------- game saves outside the apps' folders
# emulators keep them next to the games, or in folders of their own in shared storage
saves_root() { case $1 in int) echo "$X/data/media/0" ;; sd) echo "$SD" ;; esac; }
find_saves() {   # in the current folder -> $W/savelist, one per line
  find . \( -path ./Android -o -path ./DCIM -o -path ./Pictures -o -path ./Movies -o -path ./Music -o -path ./LOST.DIR -o -name '.?*' -o -name _staging \) -prune -o \
    -type f -size -262145k ! -name '*
*' \( -iname '*.srm' -o -iname '*.sav' -o -iname '*.sa1' -o -iname '*.dsv' -o -iname '*.eep' -o -iname '*.sra' -o -iname '*.fla' -o -iname '*.mpk' -o -iname '*.rtc' \
      -o -iname '*.mcr' -o -iname '*.mcd' -o -iname '*.gci' -o -iname '*.vms' -o -iname '*.vmu' -o -iname '*.state' -o -iname '*.state[0-9]*' -o -iname '*.state.auto' -o -iname '*.ppst' -o -iname '*.p2s' \
      -o -ipath '*/saves/*' -o -ipath '*/save/*' -o -ipath '*/savefiles/*' -o -ipath '*/savestates/*' -o -ipath '*/states/*' -o -ipath '*/sstates/*' -o -ipath '*/statesaves/*' \
      -o -ipath '*/memcards/*' -o -ipath '*/memcard/*' -o -ipath '*/savedata/*' -o -ipath '*/ppsspp_state/*' -o -ipath '*/save-backups/*' -o -ipath '*/game saves/*' \
      -o \( \( -ipath '*/nand/*' -o -ipath '*/sdmc/*' \) ! -ipath '*/content/*' ! -ipath '*/contents/*' ! -ipath '*/cache/*' \) \) -print 2>/dev/null | LC_ALL=C sort > $W/savelist
  [ -s $W/savelist ]
}
saves_info() {
  local k
  for k in int sd; do
    ( cd "$(saves_root $k)" 2>/dev/null || exit 0
      find_saves || exit 0
      tr '\n' '\000' < $W/savelist > $W/names
      tally $k )
  done
}

app_info() {   # package -> what is recorded about it
  echo "versionCode $(field versionCode)"
  echo "versionName $(field versionName)"
  echo "installer $(field installerPackageName)"
  echo "signature $(signature)"
  pm path "$1" 2>/dev/null | tr -d '\r' | sed -n 's/^package://p' | while IFS= read -r a; do echo "apk $(stat -c %s "$X$a") $a"; done
  granted | sed 's/^/perm /'
  special "$1"
  for k in ce de ext obb; do measure "$1" $k; done
}
info_of() { case $1 in $SAVES) saves_info ;; $SYSTEM) sys_info ;; *) app_info "$1" ;; esac > "$2" 2>/dev/null; }

# ---------------------------------------------------------------- Wi-Fi and the Thor's settings
# Only settings on this list are put back: how the Thor looks, sounds and plays. Never ids, counters, setup state or
# debugging switches.
KEEP_system="fan_mode fan_speed fan_thermal_management_area performance_mode is_quick_set_performance_and_fan_enable
percent_80_charge_limit joystick_light_enabled joystick_led_light_picker_color led_light_brightness_percent flip_button_layout
temp_abxy_layout_mode trigger_input_mode no_create_gamepad_button_layout prevent_press_home_accidentally
enable_system_key_focus_lock dual_screen_brightness_level dual_screen_display_mode secondary_screen_volume_level dim_screen
display_color_mode close_screen_when_output_video force_landscape force_landscape_when_output_video
no_auto_sleep_when_output_video is_show_floatingIcon my_equalizer_enable my_equalizer_presets peak_refresh_rate
min_refresh_rate screen_brightness screen_brightness_mode screen_off_timeout font_scale accelerometer_rotation user_rotation
status_bar_show_battery_percent status_bar_network_speed time_12_24 haptic_feedback_enabled sound_effects_enabled
lockscreen_sounds_enabled notification_light_pulse vibrate_when_ringing pointer_speed"
KEEP_secure="customer_display_color_temperature double_tap_to_wake wake_gesture_enabled sleep_timeout
swipe_bottom_to_notification_enabled screensaver_enabled screensaver_activate_on_dock long_press_timeout notification_badging
notification_bubbles show_ime_with_hard_keyboard sysui_qs_tiles"
KEEP_global="hide_nav_bar side_button button_set lid_behavior smart_illuminate_enabled second_disable_back_gesture
corner_roundness burn_in_protection zram_enabled stay_on_while_plugged_in heads_up_notifications_enabled
window_animation_scale transition_animation_scale animator_duration_scale auto_time auto_time_zone wifi_wakeup_enabled
wifi_scan_always_enabled wifi_sleep_policy"
# AYN's own apps: button mappings, per-game profiles, lights. They run as the system itself, so they are not paused.
AYN="com.odin.mapping com.odin.gameassistant com.odin.settings com.odin.dualscreen.assistant"

wifi_list() {   # the saved networks, one per line: type, hidden, joins by itself, metered, MAC setting, name, password (XML text, tab-separated)
  local f
  for f in $X/data/misc/apexdata/com.android.wifi/WifiConfigStore.xml $X/data/misc_ce/0/apexdata/com.android.wifi/WifiConfigStore.xml; do
    [ -f $f ] && awk 'BEGIN { RS = "<" }
      function val() { if (match($0, /value="[^"]*"/)) return substr($0, RSTART + 7, RLENGTH - 8); return "" }
      function txt(t) { t = substr($0, index($0, ">") + 1); gsub(/[\t\r\n]/, "", t); return t }
      /^WifiConfiguration>/ { on = 1; ssid = psk = type = ""; hid = "false"; join = "true"; met = 0; mac = "" }
      !on { next }
      /^string name="SSID"/ { ssid = txt() }
      /^string name="PreSharedKey"/ { psk = txt() }
      /^boolean name="HiddenSSID"/ { hid = val() }
      /^boolean name="AutoJoinEnabled"/ { join = val() }
      /^int name="MeteredOverride"/ { met = val() }
      /^int name="MacRandomizationSetting"/ { mac = val() }
      /^int name="SecurityType"/ { t = val() }
      /^boolean name="IsAddedByAutoUpgrade"/ { if (val() != "true" && type == "") type = t }
      /^\/WifiConfiguration>/ { on = 0; if (ssid != "") printf "%s\t%s\t%s\t%s\t%s\t%s\t%s\n", type, hid, join, met, mac, ssid, psk }' $f
  done | LC_ALL=C sort -u
}
# AYN's apps keep their data in the part that can be read before the Thor is unlocked (de); other versions may use ce
ayn_dir() { if [ $1 = de ]; then echo $X/data/user_de/0/$2; else echo $X/data/data/$2; fi; }
ayn_items() { ls -A "$1" 2>/dev/null | grep -v -x -e cache -e code_cache -e lib -e '\.romtools-.*'; }
ayn_pids() {    # $1 app, $2 its user: its running programs. Many system programs share that user, so the name decides
  local q n
  for q in $(uid_pids $2); do
    n=$(cat $X/proc/$q/cmdline 2>/dev/null | tr '\000' '\n' | head -n 1)
    case $n in "$1"|"$1":*) echo $q ;; esac
  done
}
sys_info() {    # makes $W/sys, the folder that is backed up
  local t k p d n
  rm -rf "${W:?}/sys"; mkdir -p $W/sys/look-up || return
  wifi_list > $W/sys/wifi.txt
  for t in system secure global; do
    settings list $t 2>/dev/null | tr -d '\r' > $W/sys/look-up/settings-$t.txt
    eval "k=\$KEEP_$t"
    echo $k | tr ' ' '\n' > $W/keep
    awk -F = 'NR == FNR { keep[$1]; next } ($1 in keep) && $2 != "null"' $W/keep $W/sys/look-up/settings-$t.txt | LC_ALL=C sort > $W/sys/$t.txt
  done
  # settings that name apps: put back for the apps that are there by then
  { awk -F = '$1 ~ /^(default_input_method|enabled_input_methods|autofill_service|enabled_accessibility_services|enabled_notification_listeners|screensaver_components|navigation_mode|ui_night_mode)$/ && $2 != "null" && $2 != ""' $W/sys/look-up/settings-secure.txt | LC_ALL=C sort
    echo "home=$(cmd package resolve-activity --brief -a android.intent.action.MAIN -c android.intent.category.HOME 2>/dev/null | tr -d '\r' | tail -n 1)"
    echo "timezone=$(getprop persist.sys.timezone)"
    dumpsys deviceidle whitelist 2>/dev/null | tr -d '\r' | awk -F , '$1 == "user" { print "nolimit=" $2 }' | LC_ALL=C sort
  } > $W/sys/apps.txt
  for p in $AYN; do
    for k in ce de; do
      d=$(ayn_dir $k $p)
      [ -d $d ] && [ -n "$(ayn_items $d)" ] || continue
      mkdir -p $W/sys/ayn/$p/$k
      ayn_items $d | while IFS= read -r n; do cp -a "$d/$n" $W/sys/ayn/$p/$k/ 2>/dev/null; done
      [ "$(du -sk $W/sys/ayn/$p/$k 2>/dev/null | cut -f 1)" -lt 51200 ] || rm -rf "${W:?}/sys/ayn/${p:?}/${k:?}"      # no setup is that big
    done
    [ -d $W/sys/ayn/$p ] || continue
    dump $p && field versionName > $W/sys/ayn/$p/version || rm -rf "${W:?}/sys/ayn/${p:?}"
  done
  # what counts as a change: the content, but not the long lists that are only there to look things up in
  ( cd $W/sys && find . -type f ! -path './look-up/*' ! -name '*-journal' ! -name '*-shm' | LC_ALL=C sort > $W/names
    while IFS= read -r k; do sha256sum "$k"; done < $W/names > $W/sums
    k=$(while IFS= read -r k; do stat -c %s "$k"; done < $W/names | awk '{ s += $1 } END { printf "%.0f", s }')
    echo "root sys $k $(wc -l < $W/names | tr -d ' ') $(sha256sum < $W/sums | cut -c 1-64)"
    echo "once sys $k" )
}
plain() { printf '%s' "$1" | sed -e 's/&quot;/"/g' -e "s/&apos;/'/g" -e 's/&lt;/</g' -e 's/&gt;/>/g' -e "s/&#39;/'/g" -e 's/&#34;/"/g' -e 's/&amp;/\&/g'; }
has_app() { good_name "$1" && pm path "$1" > /dev/null 2>&1 < /dev/null; }
only_there() {  # a list of components with ":" between them -> those whose app is installed
  local c out rest
  out=; rest=$1:
  while [ -n "$rest" ]; do c=${rest%%:*}; rest=${rest#*:}; has_app "${c%%/*}" && out="$out${out:+:}$c"; done
  printf '%s' "$out"
}
add_list() {    # $1 setting, $2 components: adds them to what is set now
  local now c rest
  now=$(settings get secure $1 2>/dev/null < /dev/null | tr -d '\r'); [ "$now" != null ] || now=
  rest=$2:
  while [ -n "$rest" ]; do c=${rest%%:*}; rest=${rest#*:}; [ -n "$c" ] || continue; case :$now: in *":$c:"*) ;; *) now="$now${now:+:}$c" ;; esac; done
  [ -z "$now" ] || settings put secure $1 "$now" > /dev/null 2>&1 < /dev/null
}
NOTE=
note() { NOTE="$NOTE${NOTE:+. }$1"; }
put_wifi() {    # $1 wifi.txt
  local tab type hid join met mac ssid psk kind was bad hex
  [ -s "$1" ] || return 0
  tab=$(printf '\t'); bad=0
  was=$(settings get global wifi_on 2>/dev/null < /dev/null | tr -d '\r')
  cmd wifi set-wifi-enabled enabled > /dev/null 2>&1 < /dev/null; sleep 2
  # "|" keeps empty fields apart (a tab would swallow them); one in a name is written as its number meanwhile
  sed -e 's/|/\&#124;/g' -e "s/$tab/|/g" "$1" > $W/wifi.now
  while IFS='|' read -r type hid join met mac ssid psk <&5; do
    case $type in 0) kind=open ;; 2) kind=wpa2 ;; 4) kind=wpa3 ;; 6) kind=owe ;; *) bad=$((bad + 1)); continue ;; esac
    ssid=$(plain "$ssid" | sed 's/&#124;/|/g'); psk=$(plain "$psk" | sed 's/&#124;/|/g')
    hex=
    case $ssid in \"*\") ssid=${ssid#\"}; ssid=${ssid%\"} ;; *) hex=1 ;; esac       # a name without quotes is in hex digits
    set -- "$ssid" $kind
    case $kind in wpa2|wpa3) case $psk in \"*\") psk=${psk#\"}; set -- "$@" "${psk%\"}" ;; *) bad=$((bad + 1)); continue ;; esac ;; esac
    [ -z "$hex" ] || set -- "$@" -x
    [ "$hid" != true ] || set -- "$@" -h
    [ "$join" != false ] || set -- "$@" -d
    [ "$met" != 1 ] || set -- "$@" -m
    case $mac in 0) set -- "$@" -r none ;; 1) set -- "$@" -r persistent ;; esac
    case $(cmd wifi add-network "$@" 2>&1 < /dev/null) in *"Save successful"*) ;; *) bad=$((bad + 1)) ;; esac
  done 5< $W/wifi.now
  rm -f $W/wifi.now
  [ "$was" != 0 ] || cmd wifi set-wifi-enabled disabled > /dev/null 2>&1 < /dev/null
  [ $bad = 0 ] || note "$bad Wi-Fi network(s) have to be set up by hand"
}
put_ayn() {     # $1 folder with one folder per AYN app
  local p d n u g l k q old new pids bad
  for p in $AYN; do
    [ -d "$1/$p/ce" ] || [ -d "$1/$p/de" ] || continue
    dump $p || continue
    if [ "$(field versionName)" != "$(cat "$1/$p/version")" ]; then note "${p##*.} kept as it is, because its version differs from the backup"; continue; fi
    pids=; bad=
    for k in ce de; do
      d=$(ayn_dir $k $p)
      [ -d $d ] && [ -d "$1/$p/$k" ] || continue
      u=$(stat -c %u $d); g=$(stat -c %g $d); l=$(label_of $d); old=$d/.romtools-old; new=$d/.romtools-new
      # left by a run that was cut off: the files it had set aside come first
      if [ -d $old ]; then
        ls -A $old | while IFS= read -r n; do rm -rf "${d:?}/${n:?}"; mv "$old/$n" $d/; done
        rm -rf "${old:?}"
      fi
      rm -rf "${new:?}"; mkdir $new || { bad=1; continue; }
      if ! cp -a "$1/$p/$k/." $new/ 2>/dev/null; then rm -rf "${new:?}"; bad=1; continue; fi
      chown -R $u:$g $new
      [ -z "$l" ] || chcon -hR "$l" $new 2>/dev/null
      # Android does not close these apps when asked ("force-stop" leaves them running), and they would write what they
      # remember over the files. So they stand still during the swap, and then end without a chance to write.
      for q in $(ayn_pids $p $u); do kill -STOP $q 2>/dev/null; pids="$pids $q"; done
      mkdir $old
      ls -A $new > $W/names
      while IFS= read -r n <&6; do
        if [ -e "$d/$n" ] && ! mv "$d/$n" $old/; then bad=1; continue; fi
        mv "$new/$n" $d/ || { bad=1; [ ! -e "$old/$n" ] || mv "$old/$n" $d/; }
      done 6< $W/names
      rm -rf "${old:?}" "${new:?}"
    done
    for q in $pids; do kill -KILL $q 2>/dev/null; done      # Android starts them again by itself
    [ -z "$bad" ] || note "${p##*.} could not be put back completely"
  done
}
settle() {      # $1 folder with system.txt ...: some settings change others (the performance mode picks a fan mode), so look again
  local t v k try off now
  for try in 1 2 3; do
    sleep 2; off=0
    for t in system secure global; do
      while IFS= read -r v <&5; do
        k=${v%%=*}; v=${v#*=}
        case $k in ''|*[!A-Za-z0-9_.]*) continue ;; esac
        eval "now=\$KEEP_$t"; case " $(echo $now) " in *" $k "*) ;; *) continue ;; esac
        [ "$(settings get $t $k 2>/dev/null < /dev/null | tr -d '\r')" = "$v" ] && continue
        off=$((off + 1)); settings put $t $k "$v" > /dev/null 2>&1 < /dev/null
      done 5< "$1/$t.txt"
    done
    [ $off != 0 ] || return 0
  done
  note "$off setting(s) did not stay as in the backup"
}
restore_system() {   # $1 backup folder; what is set now is kept as an older backup first
  local now rc t k v
  grep -q '^file .* sys.tar$' $W/saved.txt || { MSG="its backup is not complete"; return 1; }
  now=$STORE/Older/$SYSTEM/$(date +%s)
  sys_info > $W/info 2>/dev/null
  PHASE=copy
  write_backup $SYSTEM "$now~new" ""; rc=$?
  [ $rc = 0 ] || { rm -rf "${now:?}~new"; [ $rc = 99 ] || MSG="the settings you have now could not be kept first: $MSG"; return $rc; }
  mv "$now~new" "$now"
  PHASE=restore; status
  rm -rf "${W:?}/put"; mkdir -p $W/put
  ( cd $W/put && tar -xf "$1/sys.tar" 2> $W/tar.err ) && [ -f $W/put/global.txt ] || { rm -rf "${W:?}/put"; MSG="it could not be unpacked"; return 1; }
  NOTE=
  put_ayn $W/put/ayn
  for t in system secure global; do
    eval "now=\$KEEP_$t"; now=" $(echo $now) "
    while IFS= read -r v <&5; do
      k=${v%%=*}; v=${v#*=}
      case $k in ''|*[!A-Za-z0-9_.]*) continue ;; esac
      case $now in *" $k "*) settings put $t $k "$v" > /dev/null 2>&1 < /dev/null ;; esac
    done 5< $W/put/$t.txt
  done
  while IFS= read -r v <&5; do
    k=${v%%=*}; v=${v#*=}
    [ -n "$v" ] || continue
    case $k in
      enabled_input_methods) v=$(only_there "$v"); while [ -n "$v" ]; do t=${v%%:*}; ime enable "${t%%;*}" > /dev/null 2>&1 < /dev/null; case $v in *:*) v=${v#*:} ;; *) v= ;; esac; done ;;
      enabled_accessibility_services) v=$(only_there "$v"); [ -z "$v" ] || { add_list $k "$v"; settings put secure accessibility_enabled 1 > /dev/null 2>&1 < /dev/null; } ;;
      enabled_notification_listeners) v=$(only_there "$v"); while [ -n "$v" ]; do cmd notification allow_listener "${v%%:*}" > /dev/null 2>&1 < /dev/null; case $v in *:*) v=${v#*:} ;; *) v= ;; esac; done ;;
      autofill_service|screensaver_components) has_app "${v%%/*}" && settings put secure $k "$v" > /dev/null 2>&1 < /dev/null ;;
      navigation_mode) case $v in 0) t=threebutton ;; 2) t=gestural ;; *) continue ;; esac; cmd overlay enable-exclusive --category com.android.internal.systemui.navbar.$t > /dev/null 2>&1 < /dev/null ;;
      ui_night_mode) case $v in 1) t=no ;; 2) t=yes ;; 0) t=auto ;; *) continue ;; esac; cmd uimode night $t > /dev/null 2>&1 < /dev/null ;;
      home) if has_app "${v%%/*}"; then cmd package set-home-activity "$v" > /dev/null 2>&1 < /dev/null; settings put system default_launcher "${v%%/*}" > /dev/null 2>&1 < /dev/null; else note "the home app of the backup is not installed"; fi ;;
      timezone) case $v in *[!A-Za-z0-9_/+-]*) ;; *) cmd alarm set-timezone "$v" > /dev/null 2>&1 < /dev/null ;; esac ;;
      nolimit) has_app "$v" && cmd deviceidle whitelist "+$v" > /dev/null 2>&1 < /dev/null ;;
    esac
  done 5< $W/put/apps.txt
  # last, when the keyboards are switched on
  v=$(sed -n 's/^default_input_method=//p' $W/put/apps.txt); [ -n "$v" ] && has_app "${v%%/*}" && ime set "$v" > /dev/null 2>&1 < /dev/null
  put_wifi $W/put/wifi.txt
  settle $W/put
  rm -rf "${W:?}/put" "${W:?}/sys"      # the passwords do not stay in the app's folder
  MSG=$NOTE
  return 0
}

# ---------------------------------------------------------------- one backup folder
compared() { grep -v -e '^#' -e '^package ' -e '^date ' -e '^file ' -e '^closed ' -e '^once ' "$1" | LC_ALL=C sort; }
same_as() {   # $1 app.txt, $2 info
  grep -q '^root .* -$' "$2" && return 1
  compared "$1" > $W/c1; compared "$2" > $W/c2
  cmp -s $W/c1 $W/c2
}
whole() {     # $1 backup folder: every file there with its size
  local x s h f
  [ -f "$1/app.txt" ] || return 1
  grep '^file ' "$1/app.txt" > $W/files || return 1
  while read -r x s h f; do [ "$(stat -c %s "$1/$f" 2>/dev/null)" = "$s" ] || return 1; done < $W/files
}
sum_of() { awk -v k="$2" '$1 == k { s += (k == "root" || k == "once") ? $3 : $2 } END { printf "%.0f", s }' "$1"; }

mend() {      # finishes or undoes what an interrupted run left on the card
  local d
  for d in $STORE/Apps/*~new; do
    [ -d "$d" ] || continue
    if [ -f "$d/ready" ]; then put_in_place "${d%~new}"; else rm -rf "$d"; fi
  done
  for d in $STORE/Apps/*~old; do
    [ -d "$d" ] || continue
    if [ -d "${d%~old}" ]; then rm -rf "$d"; else mv "$d" "${d%~old}"; fi
  done
  rm -rf $STORE/Older/*/*~new
}
# ~new is complete once "ready" is there; "ready" names the files that did not change and move over from the
# backup it replaces, and the first line says where that one goes ("-" = deleted). Can be repeated at any point.
put_in_place() {
  local final new old f
  final=$1; new=$1~new
  { read -r old; while IFS= read -r f; do [ -f "$new/$f" ] || mv "$final/$f" "$new/$f" || return 1; done; } < "$new/ready"
  if [ -d "$final" ]; then
    if [ "$old" != - ]; then
      mkdir -p "$STORE/Older/${final##*/}" && mv "$final" "$STORE/Older/${final##*/}/$old" || return 1
    else rm -rf "$final"; fi
  fi
  mv "$new" "$final" && rm -f "$final/ready"
  sync
}

tar_run() {   # $1 folder, $2 kind; writes the tar to stdout
  local f
  cd "$1" || return 1
  case $2 in
    int|sd) exec tar --numeric-owner -cf - -T $W/savelist 2> $W/tar.err ;;
    sys) exec tar --numeric-owner -cf - . 2> $W/tar.err ;;
  esac
  tops $2 || return 1
  set --
  while IFS= read -r f; do set -- "$@" "$f"; done < $W/tops
  find "$@" \( -type s -o -type p \) -print 2>/dev/null | sed 's/[][\\*?]/\\&/g' > $W/skip      # sockets and pipes cannot be stored
  set -- --numeric-owner -cf -
  while IFS= read -r f; do set -- "$@" "--exclude=$f"; done < $W/skip
  while IFS= read -r f; do set -- "$@" "$f"; done < $W/tops
  exec tar "$@" 2> $W/tar.err
}
copy_run() {  # $1 target, then the command that makes the data: writes it and its SHA-256
  local to
  to=$1; shift
  { ( echo $BASHPID > $W/src; "$@" ); echo $? > $W/rc1; } | { tee "$to"; echo $? > $W/rc2; } | sha256sum > $W/sum
}
copy() {      # $1 target, rest = command -> adds a "file" line to $W/new.txt
  local to s rc
  to=$1
  rm -f $W/rc1 $W/rc2 $W/sum
  guarded "$to" copy_run "$@"
  [ $? = 99 ] && return 99
  [ "$(cat $W/rc2 2>/dev/null)" = 0 ] || { MSG="the card could not be written"; return 1; }
  [ "$(cat $W/rc1 2>/dev/null)" = 0 ] || { MSG="reading its files failed: $(head -n 1 $W/tar.err 2>/dev/null)"; return 1; }
  s=$(stat -c %s "$to")
  echo "file $s $(cut -c 1-64 $W/sum) ${to##*/}" >> $W/new.txt
}
cat_run() { exec cat "$1"; }
check_run() { echo $BASHPID > $W/src; exec sha256sum < "$1" > $W/sum; }
check_file() {   # $1 file, $2 hash
  PHASE=check; status
  guarded "" check_run "$1"
  [ $? = 99 ] && return 99
  [ "$(cut -c 1-64 $W/sum)" = "$2" ]
}
# a tar must hold at least its data and end with two empty blocks (toybox tar can report success on a cut one)
tar_ends() { [ "$(tail -c 1024 "$1" | tr -d '\000' | wc -c | tr -d ' ')" = 0 ] && [ $(($(stat -c %s "$1") % 512)) = 0 ]; }

# makes the backup of $1 from $W/info in the folder $2; $3 = folder whose unchanged files can be reused ("" = none)
# 0 done, 1 failed (MSG), 99 stopped
write_backup() {
  local p dest from what a b c d name line f rc o x s h
  p=$1; dest=$2; from=$3
  rm -rf "$dest"; mkdir -p "$dest" || { MSG="the card could not be written"; return 1; }
  : > $W/reuse
  { echo "# ROM Tools app backup. The .apk files are the app; ce, de = its private data, ext = Android/data, obb = Android/obb."
    echo "package $p"; echo "date $(date '+%Y-%m-%d %H:%M')"; cat $W/info; } > $W/new.txt
  TOTAL=$(awk '$1 == "once" { s += $3 } $1 == "apk" { s += $2 } END { printf "%.0f", s }' $W/info); DONE=0
  grep -e '^apk ' -e '^root ' $W/info > $W/parts
  while read -r what a b c d <&3; do
    if [ $what = apk ]; then name=${b##*/}; else name=$a.tar; fi
    case $name in *[!A-Za-z0-9._-]*|.*|-*) MSG="an installer file has an unexpected name ($name)"; return 1 ;; esac
    if [ -n "$from" ]; then
      if [ $what = apk ]; then line="apk $a $b"; else line="root $a $b $c $d"; fi
      if grep -qxF "$line" "$from/app.txt" && f=$(grep "^file [0-9]* [0-9a-f]* $name\$" "$from/app.txt"); then
        echo "$f" >> $W/new.txt; echo "$name" >> $W/reuse
        DONE=$(awk -v a=$DONE -v b="${f#file }" 'BEGIN { split(b, x, " "); printf "%.0f", a + x[1] }')
        continue
      fi
    fi
    PHASE=copy; status
    if [ $what = apk ]; then copy "$dest/$name" cat_run "$X$b"
    else
      if [ $a = int ] || [ $a = sd ]; then ( cd "$(saves_root $a)" && find_saves ); copy "$dest/$name" tar_run "$(saves_root $a)" $a
      elif [ $a = sys ]; then copy "$dest/$name" tar_run $W/sys $a
      else copy "$dest/$name" tar_run "$(root_of $p $a)" $a; fi
    fi
    rc=$?; [ $rc = 0 ] || return $rc
    if [ $what = apk ]; then [ "$(stat -c %s "$dest/$name")" = "$a" ] || { MSG="the copy of $name is not complete"; return 1; }
    else
      o=$(awk -v k=$a '$1 == "once" && $2 == k { print $3 }' $W/info)
      tar_ends "$dest/$name" && awk -v s="$(stat -c %s "$dest/$name")" -v o=$o -v n=$c 'BEGIN { exit !(s >= o) }' || { MSG="the copy of its $a folder is not complete"; return 1; }
    fi
  done 3< $W/parts
  thaw          # everything is read: the app can go on while the card is checked
  sync; echo 1 > $X/proc/sys/vm/drop_caches 2>/dev/null      # read it back from the card, not from memory
  grep '^file ' $W/new.txt > $W/written
  while read -r x s h f <&3; do
    grep -qxF "$f" $W/reuse && continue
    check_file "$dest/$f" $h; rc=$?
    [ $rc = 99 ] && return 99
    [ $rc = 0 ] || { MSG="the card gave back something else than was written ($f). The card may be failing"; return 1; }
  done 3< $W/written
  cp $W/new.txt "$dest/app.txt" || { MSG="the card could not be written"; return 1; }
}

busy_app() {  # $1 package, $2 uid: plays sound, or works in the background (a download, a call): leave it for later
  dumpsys audio 2>/dev/null | grep 'state:started' | grep -q "u/pid:$2/" && return 0
  dumpsys activity services "$1" 2>/dev/null | grep -q 'isForeground=true' || { rm -f $B/busy-$1; return 1; }
  # not for ever: some apps always have something running
  if [ ! -f $B/busy-$1 ]; then touch $B/busy-$1; return 0; fi
  [ $(($(date +%s) - $(stat -c %Y $B/busy-$1))) -lt 172800 ]
}

SAVED=0; SAME=0; FAILED=0; LATER=0; BYTES=0
backup_one() {   # $1 package, $2 = 1 also when it became much smaller; 99 = stop everything
  local p force final before now old from size last made need room rc o
  p=$1; force=$2
  PKG=$p; PHASE=look; DONE=0; TOTAL=0; MSG=; status
  final=$STORE/Apps/$p
  U=
  if [ $p != $SAVES ] && [ $p != $SYSTEM ]; then
    dump "$p" || return 0
    U=$(uid_of "$p")
    [ -n "$U" ] || { MSG="its private folder cannot be read (unlock the Thor once after switching it on)"; return 1; }
    [ "$U" -ge 10000 ] || return 0
    shared_uid "$p" "$U" && { MSG="it shares its data with another app, so it cannot be backed up on its own"; return 1; }
  fi
  info_of $p $W/info
  go_on || return 99
  if [ $p = $SAVES ] || [ $p = $SYSTEM ]; then grep -q '^root ' $W/info || return 0
  else grep -q '^apk ' $W/info || { MSG="Android does not say where its installer is"; return 1; }; fi
  if whole "$final"; then
    if same_as "$final/app.txt" $W/info; then SAME=$((SAME + 1)); problem $p ""; return 0; fi
    before=$(sum_of "$final/app.txt" root); now=$(sum_of $W/info root)
    if [ "$force" != 1 ] && awk -v a=$before -v b=$now 'BEGIN { exit !(a >= 1048576 && b < a / 4) }'; then
      MSG="It has far less data than its backup, as after a reset. The older backup was kept. Use Back up now on this app to replace it"; return 1
    fi
  fi
  size=$(awk '$1 == "once" { s += $3 } $1 == "apk" { s += $2 } END { printf "%.0f", s }' $W/info)
  if [ -n "$SMALLFIRST" ] && awk -v s=$size -v m=$SMALL 'BEGIN { exit !(s > m) }'; then echo "$size $p" >> $W/bigger; return 98; fi
  if [ $MODE = auto ] && [ -n "$U" ] && busy_app $p $U; then LATER=$((LATER + 1)); return 0; fi
  if [ -n "$U" ]; then freeze $U; info_of $p $W/info; fi
  grep -q '^root .* unreadable$' $W/info && { thaw; MSG="its files cannot be read"; return 1; }
  # the one it replaces: kept as an older version (small apps, at most one a day), or its unchanged files reused
  old=-; from=
  if whole "$final"; then
    from=$final
    size=$(sum_of "$final/app.txt" file)
    last=$(ls "$STORE/Older/$p" 2>/dev/null | grep '^[0-9]*$' | sort -n | tail -n 1)
    if awk -v s=$size -v m=$SMALL 'BEGIN { exit !(s <= m) }'; then
      made=$(stat -c %Y "$final/app.txt")
      if [ -z "$last" ] || [ $((made - last)) -ge 72000 ]; then old=$made; from=; fi
    fi
  fi
  need=$(awk '$1 == "once" { s += $3 } $1 == "apk" { s += $2 } END { printf "%.0f", s / 1024 * 1.02 + 524288 }' $W/info)
  room=$(free_kb "$SD")
  if [ "${room:-0}" -lt "$need" ]; then thaw; MSG="not enough room on the card: it needs $((need / 1024)) MB free, and $((${room:-0} / 1024)) MB is"; return 1; fi
  if fat32 && awk '$1 == "once" && $3 > 4200000000 { f = 1 } END { exit !f }' $W/info; then thaw; MSG="it is bigger than 4 GB, and the card's format (FAT32) cannot hold such files. Formatting the card as exFAT solves that"; return 1; fi
  write_backup $p "$final~new" "$from"; rc=$?
  thaw
  if [ $rc != 0 ]; then rm -rf "$final~new"; return $rc; fi
  { echo "$old"; cat $W/reuse; } > "$final~new/ready"
  sync
  put_in_place "$final" || { MSG="the card could not be written"; return 1; }
  ls "$STORE/Older/$p" 2>/dev/null | grep '^[0-9]*$' | sort -rn | tail -n +$((KEEP + 1)) | while read -r o; do rm -rf "$STORE/Older/$p/$o"; done
  SAVED=$((SAVED + 1)); BYTES=$(awk -v a=$BYTES -v b=$DONE 'BEGIN { printf "%.0f", a + b }')
  problem $p ""
  return 0
}

make_list() {   # what is on the card -> $B/list: package|seconds|bytes|version|older seconds,...
  local d p
  { echo "card $(free_kb "$SD") $(du -sk "$STORE" 2>/dev/null | cut -f 1)"
    for d in $STORE/Apps/*; do
      p=${d##*/}
      good_name "$p" && whole "$d" || continue
      echo "app $p|$(stat -c %Y "$d/app.txt")|$(sum_of "$d/app.txt" file)|$(sed -n 's/^versionName //p' "$d/app.txt" | head -n 1 | tr -d '|')|$(ls "$STORE/Older/$p" 2>/dev/null | grep '^[0-9]*$' | sort -rn | tr '\n' ',')"
    done; } > $W/list.tmp
  give $W/list.tmp $B/list
}
report() { { echo "time $(date +%s)"; echo "mode $MODE"; echo "saved $SAVED"; echo "same $SAME"; echo "failed $FAILED"; echo "later $LATER"; echo "bytes $BYTES"; echo "why ${WHY:-done}"; echo "text $1"; } > $W/last.tmp; give $W/last.tmp $B/last; }

# every run that is cut off starts the app it was at again, so one huge app must not keep the others waiting:
# small apps go first, then the big ones from small to big
backup_all() {
  local p
  pm list packages -3 -U 2>/dev/null | tr -d '\r' > $W/third
  pm list packages -U 2>/dev/null | tr -d '\r' > $W/uids
  { echo $SYSTEM; echo $SAVES; sed -n 's/^package:\([^ ]*\).*/\1/p' $W/third | LC_ALL=C sort; } > $W/all
  : > $W/todo
  while read -r p; do
    good_name "$p" && [ $p != $ME ] || continue
    grep -qx "skip $p" $B/config 2>/dev/null && continue
    echo $p >> $W/todo
  done < $W/all
  [ -z "$ONE" ] || echo "$ONE" > $W/todo
  COUNT=$(wc -l < $W/todo | tr -d ' ')
  : > $W/bigger
  SMALLFIRST=1; [ -z "$ONE" ] || SMALLFIRST=
  backup_these
  SMALLFIRST=
  [ -z "$WHY" ] && [ -s $W/bigger ] || return 0
  sort -n $W/bigger | sed 's/^[0-9]* //' > $W/todo
  backup_these
}
backup_these() {
  local q rc
  while read -r q <&4; do
    INDEX=$((INDEX + 1))
    go_on || break
    if [ -n "$ONE" ]; then backup_one $q 1; else backup_one $q 0; fi
    rc=$?
    [ $rc = 99 ] && break
    if [ $rc = 98 ]; then INDEX=$((INDEX - 1)); continue; fi
    if [ $rc != 0 ]; then FAILED=$((FAILED + 1)); problem $q "$MSG"; fi
  done 4< $W/todo
}

# ---------------------------------------------------------------- restore (the swap and its undo: as in thor-helper.sh)
entries() {
  local f
  for f in * .[!.]* ..?*; do
    [ -e "$f" ] || [ -L "$f" ] || continue
    case $f in .romtools-*) continue ;; cache|code_cache|lib) case $1 in ce|de) continue ;; esac ;; esac
    printf '%s\n' "$f"
  done
}
move_all() { local f; while IFS= read -r f; do mv "$2/$f" "$3/" 2>> $W/mv.err || return 1; done < "$1"; }
put_back() {
  local f
  [ -d "$1/.romtools-old" ] || { rm -rf "$1/.romtools-new" "$1/.romtools-moved"; return 0; }
  if [ -e "$1/.romtools-moved" ]; then
    ( cd "$1" && entries $2 | while IFS= read -r f; do rm -rf "./$f"; done )
  fi
  ( cd "$1/.romtools-old" && entries obb ) > $W/back
  move_all $W/back "$1/.romtools-old" "$1" || return 1
  rm -rf "$1/.romtools-new" "$1/.romtools-moved"
  rmdir "$1/.romtools-old"
}
put_all_back() {
  local k r
  bad=; for k in ce de ext obb; do r=$(root_of "$1" $k); [ -d "$r" ] || continue; put_back "$r" $k || bad=" Part of its data is in $r/.romtools-old."; done
}
swap_in() {
  mkdir -m 700 "$1/.romtools-old" || return 1
  ( cd "$1" && entries $2 ) > $W/old
  move_all $W/old "$1" "$1/.romtools-old" || return 1
  : > "$1/.romtools-moved"
  ( cd "$1/.romtools-new" && entries obb ) > $W/new
  move_all $W/new "$1/.romtools-new" "$1"
}
install_app() {   # $1 package, $2 backup folder
  local T from inst total n a out s
  T=$X/data/local/tmp/romtools-apk
  rm -rf $T; mkdir -m 755 $T || { MSG="no room to install it"; return 1; }
  cp "$2"/*.apk $T/ && chmod 644 $T/*.apk || { rm -rf $T; MSG="its installer could not be copied"; return 1; }
  chmod 755 $T
  from=$(sed -n 's/^installer //p' "$2/app.txt" | head -n 1); inst=
  if good_name "$from" && pm path "$from" > /dev/null 2>&1; then inst="-i $from"; fi
  total=0; n=0
  for a in $T/*.apk; do n=$((n + 1)); total=$(awk -v a=$total -v b="$(stat -c %s "$a")" 'BEGIN { printf "%.0f", a + b }'); done
  if [ $n = 1 ]; then out=$(pm install -r $inst $T/*.apk 2>&1)
  else
    out=$(pm install-create -r $inst -S $total 2>&1)
    s=$(printf '%s\n' "$out" | sed -n 's/.*\[\([0-9]*\)\].*/\1/p' | head -n 1)
    if [ -n "$s" ]; then
      for a in $T/*.apk; do
        out=$(pm install-write -S "$(stat -c %s "$a")" "$s" "${a##*/}" "$a" 2>&1)
        case $out in *Success*) ;; *) break ;; esac
      done
      case $out in *Success*) out=$(pm install-commit "$s" 2>&1) ;; *) pm install-abandon "$s" > /dev/null 2>&1 ;; esac
    fi
  fi
  rm -rf $T
  case $out in *Success*) return 0 ;; esac
  MSG="Android did not install it: $(printf '%s' "$out" | cut -c 1-160)"; return 1
}
unpack_run() { echo $BASHPID > $W/src; umask 000; cd "$1" && exec tar --numeric-owner -xf "$2" 2> $W/tar.err; }

restore_saves() {   # $1 backup folder: puts the files back where they were; what is there now is kept as an older backup first
  local now rc k r f
  now=$STORE/Older/$SAVES/$(date +%s)
  saves_info > $W/info 2>/dev/null
  if grep -q '^root ' $W/info; then
    PHASE=copy
    write_backup $SAVES "$now~new" ""; rc=$?
    [ $rc = 0 ] || { rm -rf "$now~new"; [ $rc = 99 ] || MSG="the saves you have now could not be kept first: $MSG"; return $rc; }
    mv "$now~new" "$now"
  fi
  PHASE=restore; status
  for k in int sd; do
    [ -f "$1/$k.tar" ] || continue
    r=$(saves_root $k); [ -d "$r" ] || { MSG="the storage they belong to is missing"; return 1; }
    # the card's format has no owners or permissions, so tar can complain about those there: compare the files instead
    unpack_run "$r" "$1/$k.tar" & wait $!
    tar -tf "$1/$k.tar" > $W/there 2>/dev/null
    while IFS= read -r f; do [ -e "$r/$f" ] || { MSG="$f could not be put back"; return 1; }; done < $W/there
    [ $k = sd ] || ! grep -q . $W/tar.err || { MSG="some files could not be put back: $(head -n 1 $W/tar.err)"; return 1; }
    if [ $k = sd ] && grep -v -i -e chown -e chmod -e utime -e owner -e mode $W/tar.err | grep -q .; then MSG="some files could not be put back: $(head -n 1 $W/tar.err)"; return 1; fi
  done
}

restore_one() {   # $1 package, $2 older ("" = newest)
  local p dir x s h f rc have install need room kinds k g l r n what name mode how
  p=$1; PKG=$p; PHASE=check; MSG=; status
  dir=$STORE/Apps/$p
  if [ -n "$2" ]; then case $2 in *[!0-9]*) MSG="no such backup"; return 1 ;; esac; dir=$STORE/Older/$p/$2; fi
  whole "$dir" && [ "$(sed -n 's/^package //p' "$dir/app.txt")" = $p ] || { MSG="its backup is not complete"; return 1; }
  cp "$dir/app.txt" $W/saved.txt
  TOTAL=$(sum_of $W/saved.txt file); DONE=0
  # everything is checked before anything on the Thor changes
  grep '^file ' $W/saved.txt > $W/written
  while read -r x s h f <&3; do
    case $f in */*|.*|*[!A-Za-z0-9._-]*) MSG="its backup is damaged"; return 1 ;; esac
    check_file "$dir/$f" $h; rc=$?
    [ $rc = 99 ] && return 99
    [ $rc = 0 ] || { MSG="$f in the backup is damaged, so nothing was changed"; return 1; }
  done 3< $W/written
  if [ $p = $SAVES ]; then restore_saves "$dir"; return; fi
  if [ $p = $SYSTEM ]; then restore_system "$dir"; return; fi

  pm list packages -U 2>/dev/null | tr -d '\r' > $W/uids
  have=0; install=1
  if dump $p; then
    have=1
    put_all_back $p; [ -z "$bad" ] || { MSG="an earlier restore was cut off.$bad"; return 1; }
    U=$(uid_of $p)
    [ -n "$U" ] || { MSG="its private folder cannot be read (unlock the Thor once after switching it on)"; return 1; }
    [ "$U" -ge 10000 ] || { MSG="it is part of the system"; return 1; }
    shared_uid $p "$U" && { MSG="it shares its data with another app"; return 1; }
    [ "$(signature)" = "$(sed -n 's/^signature //p' $W/saved.txt)" ] || { MSG="the version on the Thor comes from another source than the one in the backup. Uninstall it first, then restore"; return 1; }
    # a newer app keeps its version: it can read its older data
    [ "$(field versionCode)" -ge "$(sed -n 's/^versionCode //p' $W/saved.txt)" ] && install=0
  fi
  need=$(awk -v i=$install '$1 == "file" { s += ($4 ~ /\.apk$/) ? (i ? 2 * $2 : 0) : $2 } END { printf "%.0f", s / 1024 + 307200 }' $W/saved.txt)
  room=$(free_kb $X/data)
  [ "${room:-0}" -ge "$need" ] || { MSG="it needs $((need / 1024)) MB free on internal storage, and $((${room:-0} / 1024)) MB is"; return 1; }
  if [ $install = 1 ]; then PHASE=install; status; install_app $p "$dir" || return 1; dump $p; U=$(uid_of $p); [ -n "$U" ] || { MSG="it was installed, but its data folder is missing"; return 1; }; fi

  kinds=
  PHASE=restore
  for k in ce de ext obb; do
    grep -q "^file .* $k.tar\$" $W/saved.txt || continue
    r=$(root_of $p $k)
    if [ ! -d "$r" ]; then
      case $k in ext) g=1078 ;; obb) g=1079 ;; *) MSG="$r is missing"; put_all_back $p; return 1 ;; esac
      mkdir "$r" 2>/dev/null && chown "$U:$g" "$r" && chmod 2770 "$r" || { MSG="$r cannot be made"; put_all_back $p; return 1; }
      l=$(label_of "$X/data/data/$p" | sed 's/:app_data_file:/:media_rw_data_file:/')
      [ -z "$l" ] || chcon "$l" "$r" 2>/dev/null
    fi
    [ ! -L "$r" ] || { MSG="$r is a link"; put_all_back $p; return 1; }
    rm -rf "$r/.romtools-new"; mkdir -m 700 "$r/.romtools-new" || { MSG="$r cannot be written"; put_all_back $p; return 1; }
    status
    guarded "" unpack_run "$r/.romtools-new" "$dir/$k.tar"; rc=$?
    [ $rc = 99 ] && { put_all_back $p; return 99; }
    n=$(cd "$r/.romtools-new" && find . \( -type f -o -type l \) -print0 | tr -cd '\000' | wc -c | tr -d ' ')
    # sockets are not in the backup; every file that was counted must be there
    [ $rc = 0 ] && [ "$n" -ge "$(awk -v k=$k '$1 == "root" && $2 == k { print $4 }' $W/saved.txt)" ] || { MSG="unpacking failed, so the app keeps its current data: $(head -n 1 $W/tar.err)"; put_all_back $p; return 1; }
    kinds="$kinds $k"
    DONE=$(awk -v a=$DONE -v b="$(stat -c %s "$dir/$k.tar")" 'BEGIN { printf "%.0f", a + b }')
  done
  if [ -n "$kinds" ]; then
    : > $W/mv.err
    for k in $kinds; do
      r=$(root_of $p $k); g=$U; case $k in ext) g=1078 ;; obb) g=1079 ;; esac
      chown -hR "$U:$g" "$r/.romtools-new" || { MSG="the owner of its files cannot be set"; put_all_back $p; return 1; }
      l=$(label_of "$r")
      if [ -n "$l" ]; then chcon -hR "$l" "$r/.romtools-new" || { MSG="its files cannot be labelled"; put_all_back $p; return 1; }; fi
    done
    stop_app $p $U
    for k in $kinds; do
      swap_in "$(root_of $p $k)" $k && continue
      MSG="its files could not be replaced, so the app keeps its current data. $(head -n 1 $W/mv.err)"; put_all_back $p; MSG="$MSG$bad"; return 1
    done
    for k in $kinds; do r=$(root_of $p $k); rm -rf "$r/.romtools-moved" "$r/.romtools-new" "$r/.romtools-old"; done
    stop_app $p $U
  fi
  grep -e '^perm ' -e '^op ' -e '^uidop ' $W/saved.txt > $W/allowed
  while read -r what name mode; do
    case $name in ''|*[!A-Za-z0-9._]*) continue ;; esac
    case $what in
      perm) pm grant $p "$name" > /dev/null 2>&1 < /dev/null ;;
      op|uidop) case $mode in allow|ignore|deny) ;; *) continue ;; esac
        how=; [ $what = uidop ] && how=--uid
        cmd appops set $how $p "$name" "$mode" > /dev/null 2>&1 < /dev/null ;;
    esac
  done < $W/allowed
  return 0
}

# after a reset or on another Thor: the apps first (small ones first), then the shared saves, and last the settings,
# which name apps that have to be there. What does not work is noted on its own line and the rest goes on.
restore_all() {   # $1 = missing: only apps that are not installed
  local d p rc
  for d in $STORE/Apps/*; do
    p=${d##*/}
    good_name "$p" && [ $p != $ME ] && whole "$d" || continue
    case $p in
      $SAVES) [ "$1" = missing ] || echo "98 0 $p" ;;
      $SYSTEM) [ "$1" = missing ] || echo "99 0 $p" ;;
      *) [ "$1" = missing ] && has_app $p && continue; echo "1 $(sum_of "$d/app.txt" file) $p" ;;
    esac
  done | sort -k 1n -k 2n | sed 's/.* //' > $W/todo
  COUNT=$(wc -l < $W/todo | tr -d ' ')
  while read -r p <&4; do
    INDEX=$((INDEX + 1))
    go_on || break
    restore_one $p ""; rc=$?
    [ $rc = 99 ] && break
    if [ $rc = 0 ]; then SAVED=$((SAVED + 1)); else FAILED=$((FAILED + 1)); fi
    problem $p "$MSG"
  done 4< $W/todo
}

# backups that ROM Tools for Windows put on the card: taken over when whole, and newer than what is here
adopt() {
  local from d rel p
  from=$SD/romtools-restore
  [ -d $from ] || return 0
  for d in $from/Apps/* $from/Older/*/*; do
    [ -d "$d" ] && whole "$d" || continue
    rel=${d#$from/}; p=${rel#*/}; p=${p%%/*}
    good_name "$p" && [ "$(sed -n 's/^package //p' "$d/app.txt")" = "$p" ] || continue
    case $rel in
      Older/*) case ${rel##*/} in *[!0-9]*) continue ;; esac; [ ! -e "$STORE/$rel" ] || continue ;;
      *) if whole "$STORE/$rel"; then
           # dates are written as 2027-01-31 18:30, so the later one sorts last
           rc=$(sed -n 's/^date //p' "$STORE/$rel/app.txt")
           [ "$(printf '%s\n%s\n' "$rc" "$(sed -n 's/^date //p' "$d/app.txt")" | sort | tail -n 1)" != "$rc" ] || continue
         fi
         rm -rf "${STORE:?}/${rel:?}" ;;
    esac
    mkdir -p "$STORE/${rel%/*}" && mv "$d" "$STORE/$rel"
  done
  rmdir $from/Older/* $from/Older $from/Apps $from 2>/dev/null      # what was not taken stays there
}

# ---------------------------------------------------------------- start
[ "$(id -u)" = 0 ] || [ -n "$X" ] || { report "root"; exit 1; }
case $MODE in auto|now|restore|restoreall|forget|list) ;; *) exit 1 ;; esac
if [ $MODE = restoreall ]; then case $ONE in ''|missing) WHICH=$ONE; ONE= ;; *) exit 1 ;; esac; fi
[ -z "$ONE" ] || good_name "$ONE" || exit 1
case $MODE in restore|forget) [ -n "$ONE" ] || exit 1 ;; esac
[ "$ONE" != $ME ] || exit 1
if [ $MODE = auto ]; then
  grep -qx 'auto 1' $B/config 2>/dev/null || exit 0
  # one full run every 6 hours at most; one that was cut off goes on at the next chance
  t=$(cat $B/complete 2>/dev/null); [ -z "$t" ] || { a=$(($(date +%s) - t)); [ $a -lt 0 ] || [ $a -ge 21600 ] || exit 0; }
  if awake || ! plugged; then exit 0; fi
fi
if ! find_card; then
  [ $MODE = list ] && { echo "card none" > $W/list.tmp; give $W/list.tmp $B/list; exit 0; }
  report "nocard"; exit 1
fi
echo romtools > $X/sys/power/wake_lock 2>/dev/null
status
[ $MODE = list ] || mend
adopt
case $MODE in
  auto|now)
    RUN=1
    backup_all
    if [ -z "$WHY" ] && [ -z "$ONE" ]; then date +%s > $W/complete.tmp; give $W/complete.tmp $B/complete; fi
    report "$(if [ -n "$ONE" ]; then echo "$ONE $MSG"; fi)"
    RUN= ;;
  restoreall)
    restore_all "$WHICH"
    report "$(if [ $COUNT = 0 ]; then echo none; fi)" ;;
  restore)
    COUNT=1; INDEX=1
    restore_one "$ONE" "$WHICH"; rc=$?
    if [ $rc = 0 ]; then SAVED=1; else FAILED=1; [ $rc = 99 ] && MSG="Stopped. Nothing was changed"; fi
    report "$ONE $MSG" ;;
  forget)
    PKG=$ONE; PHASE=delete; status
    rm -rf "$STORE/Apps/$ONE" "$STORE/Older/$ONE"; problem $ONE ""; report "$ONE" ;;
esac
make_list
exit 0
