#!/system/bin/sh
# Kirby, system governor, one session: what it is worth where Eden's threads run. Affinities are set from outside (root) in
# turns, 12 s of standing each: def (anywhere), mid (no little cores: 4-9), rec (VulkanWorker and GPU thread on 8-9, the
# CPUCore threads on 4-7), main (CPUCore_0 and GPU on 8-9, the rest on 4-7). Prints the rate, the clocks of the GPU and of
# the three CPU clusters, and the CPU time of the three busiest threads (percent of a core).
# usage: [WAIT=<file in sgtotk>:<marker>] [ROUNDS=3] sh kaff.sh <tag> <its package> <label> [prop=value...]
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; cd $R; t=$1; pkg=$2; L=${3:?usage}; shift 3
[ -n "$WAIT" ] && while ! grep -q ${WAIT#*:} sgtotk/${WAIT%%:*} 2> /dev/null; do sleep 10; done
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid $P > /dev/null; then echo busy; echo KAFF_DONE; exit 3; fi
trap 'timeout 20 am force-stop $P; for p in $(getprop | grep -o "debug\.mesa\.[a-z0-9.]*" | sort -u); do setprop $p ""; done; echo KAFF_DONE' EXIT; trap 'exit 4' INT TERM HUP
timeout 20 am force-stop $P; sleep 2; sh edeninst.sh eden/$t.zip $pkg | grep -E '^[0-9a-f]{32}'
for kv in "$@"; do setprop debug.mesa.panvk.${kv%%=*} ${kv#*=}; done
sh edenrun.sh $L kirby-forgotten-land.nsp 45 | tail -1; sh edenpad.sh A wait:25 > /dev/null
p=$(pidof $P); [ -n "$p" ] || { echo "no game"; exit 5; }
set_aff() { for d in /proc/$p/task/*; do read c < $d/comm; m=3ff
  case "$1/$c" in def/*) ;; mid/CPUCore*|mid/GPU|mid/VulkanWorker) m=3f0;; rec/GPU|rec/VulkanWorker) m=300;; rec/CPUCore*) m=f0;;
    main/CPUCore_0|main/GPU) m=300;; main/CPUCore*|main/VulkanWorker) m=f0;; esac
  case "$c" in CPUCore*|GPU|VulkanWorker) taskset -p $m ${d##*/} > /dev/null;; esac; done; }
ticks() { for d in /proc/$p/task/*; do read c < $d/comm; case "$c" in CPUCore_0|GPU|VulkanWorker) s=$(sed 's/.*) //' $d/stat); set -- $s; echo "$c $((${12} + ${13}))";; esac; done; }
r=0; while [ $r -lt ${ROUNDS:-3} ]; do r=$((r + 1)); for m in def mid rec main; do
  set_aff $m; sleep 3; ticks > sgtotk/kaff-a.txt; a=$(cut -d. -f1 /proc/uptime)
  (for i in $(seq 1 24); do echo $(cat /sys/devices/system/cpu/cpufreq/policy[048]/scaling_cur_freq); sleep 0.5; done > sgtotk/kaff-f.txt) &
  o=$(sh edenplay.sh $L-$m$r wait:12); w=$(($(cut -d. -f1 /proc/uptime) - a)); ticks > sgtotk/kaff-b.txt
  echo "$m $r fps $(echo "$o" | grep -m1 averageFPS | grep -o '[0-9.]*$') $(echo "$o" | grep -o 'clock avg [0-9]*') cpu $(awk '{a+=$1;b+=$2;c+=$3} END {printf "%d/%d/%d", a/NR/1000, b/NR/1000, c/NR/1000}' sgtotk/kaff-f.txt) $(awk -v w=$w 'NR==FNR {a[$1]=$2; next} {printf "%s %.0f%% ", $1, ($2-a[$1])/w}' sgtotk/kaff-a.txt sgtotk/kaff-b.txt) aff $(taskset -p $(grep -l '^GPU$' /proc/$p/task/*/comm | head -1 | cut -d/ -f5) | grep -o '[0-9a-f]*$') $(echo "$o" | grep -o 'faults [0-9]*')"
done; done
