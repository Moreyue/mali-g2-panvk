#!/system/bin/sh
# Kirby on exp324, PANVK_G2_PASS_MERGE 0 against 1: one diagnostics run with it on first (recstat passmerge: passes held,
# gone on with, why the others were not; the still to compare), then pinned at 1593.6 MHz (cycles against fps without the
# governor, two rounds) and unpinned (0 1 1 0, twice). A run with GPU faults ends it.
# usage: sh k445.sh  (run detached; leaves exp324 in Eden's slot, Eden stopped, no debug props, GPU limits restored)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; G=/sys/class/devfreq/gpufreq_core; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid $P > /dev/null; then echo busy; echo K445_DONE; exit 3; fi
[ -d $R/eden-before/gpu_driver ] || { echo "no eden-before"; echo K445_DONE; exit 2; }
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
restore() { pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq
  for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done; timeout 20 am force-stop $P
  echo "gpu $(cat $G/min_freq) $(cat $G/max_freq) dmesg $(faults)"; echo K445_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
gate() { [ "$(faults)" = 0 ] || { echo "fault in $1, stop"; dmesg | tail -60 > sgtotk/k445-dmesg.txt; exit 5; }; }
run() { [ $(sh touched.sh) -ge 60 ] || { echo touched; exit 4; }; sh krun.sh "$@"; gate $1; sleep 20; }
pin() { sh pinfreq.sh 1593600000 150 > /dev/null 2>&1 & run "$@"; pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq; sleep 10; }
sh edeninst.sh eden/exp324.zip ${1:?package name} | grep -E '^[0-9a-f]{32}|driver_path' | tr '\n' ' '; echo
sh kdiag2.sh k445-dm1 g2.pass.merge=1; grep -h 'recstat passmerge' sgtotk/krun/k445-dm1-ev.log | tail -3 | cut -c1-600; gate k445-dm1; sleep 10
for r in a b; do pin k445-pm0$r g2.pass.merge=0; pin k445-pm1$r g2.pass.merge=1; done
for r in a b; do
  run k445-m0$r g2.pass.merge=0; run k445-m1$r g2.pass.merge=1; run k445-m1${r}2 g2.pass.merge=1; run k445-m0${r}2 g2.pass.merge=0
done
