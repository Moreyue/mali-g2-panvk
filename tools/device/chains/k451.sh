#!/system/bin/sh
# Kirby, PANVK_G2_PASS_MERGE 0 against 1 on a new build, and the build before it (its default path changed too).
# Diagnostics first (recstat passmerge: passes held, gone on with, why the others were not; irdstat; flushes), then pinned
# at 1593.6 MHz (old, 0, 1, twice) and unpinned (0 1 1 0 old, twice). A run with GPU faults ends it.
# usage: sh k451.sh <new tag> <its package> <old tag> <its package>  (run detached, eden/<tag>.zip there; leaves the new
# one in Eden's slot, Eden stopped, no debug props, GPU limits restored)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; G=/sys/class/devfreq/gpufreq_core; cd $R
n=$1; np=$2; o=$3; op=${4:?usage}
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid $P > /dev/null; then echo busy; echo K451_DONE; exit 3; fi
[ -d $R/eden-before/gpu_driver ] || { echo "no eden-before"; echo K451_DONE; exit 2; }
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
restore() { pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq
  for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done; timeout 20 am force-stop $P
  echo "gpu $(cat $G/min_freq) $(cat $G/max_freq) dmesg $(faults)"; echo K451_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
gate() { [ "$(faults)" = 0 ] || { echo "fault in $1, stop"; dmesg | tail -60 > sgtotk/k451-dmesg.txt; exit 5; }; }
cur=; inst() { [ "$cur" = $1 ] && return; cur=$1; timeout 20 am force-stop $P; sleep 2
  sh edeninst.sh eden/$1.zip $2 | grep -E '^[0-9a-f]{32}|driver_path' | tr '\n' ' '; echo; }
run() { [ $(sh touched.sh) -ge 60 ] || { echo touched; exit 4; }; sh krun.sh "$@"; gate $1; sleep 20; }
pin() { sh pinfreq.sh 1593600000 150 > /dev/null 2>&1 & run "$@"; pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq; sleep 10; }
diag() { sh kdiag2.sh "$@"; grep -h -E 'recstat (passmerge|per_s)' sgtotk/krun/$1-ev.log | tail -4 | cut -c1-900; gate $1; sleep 10; }
inst $o $op; diag k451-do
inst $n $np; diag k451-d0 g2.pass.merge=0; diag k451-d1 g2.pass.merge=1
for r in a b; do
  inst $o $op; pin k451-po$r; inst $n $np; pin k451-p0$r g2.pass.merge=0; pin k451-p1$r g2.pass.merge=1
done
for r in a b; do
  run k451-u0$r g2.pass.merge=0; run k451-u1$r g2.pass.merge=1; run k451-u1${r}2 g2.pass.merge=1; run k451-u0${r}2 g2.pass.merge=0
  inst $o $op; run k451-uo$r; inst $n $np
done
