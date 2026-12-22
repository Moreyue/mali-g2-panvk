#!/system/bin/sh
# Kirby standing, with a scheduler trace of Eden's threads next to the driver's log of long GPU gaps ("kbase gap", exp337 or
# later), both on CLOCK_MONOTONIC. For tools/analysis/gapsched.py. Writes sgtotk/krun/<label>-{sched,freq,gaps,comm}.txt.gz.
# usage: [WAIT=<file in sgtotk>:<marker>] [SECS=3] sh ksched.sh <tag> <its package> <label> [prop=value...]
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; cd $R; t=$1; pkg=$2; L=${3:?usage}; shift 3; C=$R/sgtotk/krun; T=/sys/kernel/tracing/instances/g2; F=/sys/kernel/tracing/instances/g2f
[ -n "$WAIT" ] && while ! grep -q ${WAIT#*:} sgtotk/${WAIT%%:*} 2> /dev/null; do sleep 10; done
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid $P > /dev/null; then echo busy; echo KSCHED_DONE; exit 3; fi
fin() { for i in $T $F; do if [ -d $i ]; then echo 0 > $i/tracing_on; echo 0 > $i/events/enable; echo > $i/set_event_pid; rmdir $i; fi; done
  timeout 20 am force-stop $P; for p in $(getprop | grep -o "debug\.mesa\.[a-z0-9.]*" | sort -u); do setprop $p ""; done; echo KSCHED_DONE; }
trap fin EXIT; trap 'exit 4' INT TERM HUP
timeout 20 am force-stop $P; sleep 2; sh edeninst.sh eden/$t.zip $pkg | grep -E '^[0-9a-f]{32}'
# Without trace.after.s every event is written to the log, and recording takes three times as long.
setprop debug.mesa.panvk.g2.diagnostics 1; setprop debug.mesa.panvk.g2.trace.after.s 100000; for kv in "$@"; do setprop debug.mesa.panvk.${kv%%=*} ${kv#*=}; done
sh edenrun.sh $L kirby-forgotten-land.nsp 45 | tail -1; sh edenpad.sh A wait:30 > /dev/null
p=$(pidof $P); [ -n "$p" ] || { echo "no game"; exit 5; }
f() { sh edenplay.sh $L-$1 wait:${2:-10} | grep -E 'averageFPS|clock|faults'; }
f before
mkdir -p $T $F; for i in $T $F; do echo mono > $i/trace_clock; done; echo 6144 > $T/buffer_size_kb; echo 256 > $F/buffer_size_kb # per CPU: the game needs the memory
echo $(ls /proc/$p/task) > $T/set_event_pid; echo 1 > $F/events/power/cpu_frequency/enable
for e in sched_switch sched_waking; do echo 1 > $T/events/sched/$e/enable; done
grep . /sys/devices/system/cpu/cpufreq/policy*/scaling_cur_freq | sed 's/.*policy//'
logcat -c; echo 1 > $F/tracing_on; echo 1 > $T/tracing_on; f during ${SECS:-3}; echo 0 > $T/tracing_on; echo 0 > $F/tracing_on; f after
logcat -d | grep -o 'kbase gap: .*' | gzip > $C/$L-gaps.txt.gz; grep -v '^#' $T/trace | gzip > $C/$L-sched.txt.gz; grep -v '^#' $F/trace | gzip > $C/$L-freq.txt.gz
for d in /proc/$p/task/*; do echo "${d##*/} $(cat $d/comm)"; done | gzip > $C/$L-comm.txt.gz
ls -la $C/$L-*
