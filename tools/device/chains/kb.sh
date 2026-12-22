#!/system/bin/sh
# Kirby at 1593.6 MHz, several builds and settings in turns: k462.sh with the driver changed between runs.
# usage: [WAIT=<file in sgtotk>:<marker>] [ROUNDS=3] [GOV=1: system governor] [IDLE=60] sh kb.sh <label> <tag>[:<prop=value>,...]...
#   e.g. kb.sh k482 exp338 exp360 exp360:g2.vt.async=5   needs eden/<tag>.zip; leaves the last build installed
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; G=/sys/class/devfreq/gpufreq_core; cd $R
L=$1; shift; [ -n "$1" ] || { echo usage; exit 2; }
for a in "$@"; do [ -s eden/${a%%:*}.zip ] || { echo "no eden/${a%%:*}.zip"; echo KB_DONE; exit 2; }; done
[ -n "$WAIT" ] && while ! grep -q ${WAIT#*:} sgtotk/${WAIT%%:*} 2> /dev/null; do sleep 10; done
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid $P > /dev/null; then echo busy; echo KB_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
restore() { pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq
  for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done; timeout 20 am force-stop $P
  echo "gpu $(cat $G/min_freq) $(cat $G/max_freq) dmesg $(faults)"; echo KB_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
idle() { w=0; while [ $(sh touched.sh) -lt ${IDLE:-60} ] || pidof io.github.freefrank.lostodyssey com.totkrecompandroid > /dev/null; do [ $w -ge 480 ] && { echo touched; exit 4; }; w=$((w + 1)); sleep 30; done; }
on=
run() { l=$1; a=$2; idle; t=${a%%:*}; s=${a#$t}; s=${s#:}
  if [ "$on" != $t ]; then timeout 20 am force-stop $P; sleep 2
    m=$(sh edeninst.sh eden/$t.zip $t | grep -E '^[0-9a-f]{32}' | cut -c1-32); w=$(md5sum < drv/$t/libvulkan_panfrost.so | cut -c1-32)
    [ "$m" = "$w" ] || { echo "$t is not installed ($m, not $w)"; exit 6; }; on=$t; fi
  [ -n "$GOV" ] || (sh pinfreq.sh 1593600000 150 > /dev/null 2>&1 &)
  echo "== $l $a"; sh krun.sh $l $(echo "$s" | tr ',' ' ') > sgtotk/krun/$l.txt; cat sgtotk/krun/$l.txt; [ -n "$GOV" ] || { pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq; }
  [ "$(faults)" = 0 ] || { echo "fault in $l, stop"; exit 5; }; sleep 20; }
r=0; while [ $r -lt ${ROUNDS:-3} ]; do r=$((r + 1)); i=0
  for a in "$@"; do i=$((i + 1)); run $L-$i-$r $a
    [ $(grep -c averageFPS sgtotk/krun/$L-$i-$r.txt) -ge 2 ] || { echo "$L-$i-$r again"; timeout 20 am force-stop $P; run $L-$i-$r $a; }
  done
done
