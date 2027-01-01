# Checks on a real Thor, without root and without touching any app, that stopping a copy never ends or hangs the
# script. Push it and app/thor-backup.sh to /data/local/tmp/rtcheck, then: sh /data/local/tmp/rtcheck/thor_stop_check.sh
D=${0%/*}; W=$D/w; B=$W; STORE=; MODE=now; DONE=0; WHY=; rm -rf $W; mkdir -p $W || exit 1
go_on() { [ $(($(date +%s) - T0)) -lt 2 ]; }
thaw() { :; }; status() { :; }
trap 'echo "FAIL: TERM trap in try $i"; exit 1' TERM INT HUP
trap 'echo "ended after try $i, $bad bad"; rm -rf $W' EXIT
cp $D/thor-backup.sh $W/thor-backup.sh
sed -n -e '/^JOB=$/,/^job_run()/p' -e '/^guarded()/,/^}/p' -e '/^copy_run()/,/^}/p' $W/thor-backup.sh > $W/part.sh
. $W/part.sh
endless() { exec cat /dev/zero; }
bad=0
for i in 1 2 3 4 5 6 7 8 9 10; do
  T0=$(date +%s)
  guarded $W/out copy_run $W/out endless; rc=$?
  t=$(($(date +%s) - T0))
  echo "try $i: result $rc, $t s, $(stat -c %s $W/out) bytes"
  [ $rc = 99 ] && [ $t -le 5 ] && [ -f $W/ended ] || bad=$((bad + 1))
  rm -f $W/out
done
