#!/system/bin/sh
# Kirby on one build at 1593.6 MHz, one setting after the other, in turns, then back: what a list of settings is worth.
# Each setting is a comma-separated list of props under debug.mesa.panvk. A run with GPU faults ends it.
# usage: [WAIT=<file in sgtotk>:<marker>] [ROUNDS=2] [GOV=1: system governor instead] sh k462.sh <tag> <its package> <label> <setting> [<setting>...]
#   e.g. g2.pass.merge=1,g2.oq.lazy=5   (run detached; leaves Eden stopped, no debug props, GPU limits restored)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; G=/sys/class/devfreq/gpufreq_core; cd $R
t=$1; pkg=$2; L=$3; shift 3; [ -n "$1" ] || { echo usage; exit 2; }
[ -n "$WAIT" ] && while ! grep -q ${WAIT#*:} sgtotk/${WAIT%%:*} 2> /dev/null; do sleep 10; done
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid $P > /dev/null; then echo busy; echo K462_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
restore() { pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq
  for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done; timeout 20 am force-stop $P
  echo "gpu $(cat $G/min_freq) $(cat $G/max_freq) dmesg $(faults)"; echo K462_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
timeout 20 am force-stop $P; sleep 2; sh edeninst.sh eden/$t.zip $pkg | grep -E '^[0-9a-f]{32}'
run() { l=$1; shift; [ $(sh touched.sh) -ge 60 ] || { echo touched; exit 4; }
  [ -n "$GOV" ] || (sh pinfreq.sh 1593600000 150 > /dev/null 2>&1 &)
  sh krun.sh $l $(echo "$1" | tr ',' ' '); [ -n "$GOV" ] || { pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq; }
  [ "$(faults)" = 0 ] || { echo "fault in $l, stop"; exit 5; }; sleep 20; }
r=0; while [ $r -lt ${ROUNDS:-2} ]; do r=$((r + 1)); i=0
  for s in "$@"; do i=$((i + 1)); run $L-$i-$r "$s"; done
done
