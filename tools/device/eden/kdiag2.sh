# Kirby diagnostics run from the save: trace file in Eden's external dir, Continue, stand 40 s, copy the trace.
# The FAU promotion lines of the shaders compiled while loading go to <label>-load.log.
# usage: [PIN=1: GPU at 1593.6 MHz] [SCHED=<s>: also a scheduler trace of Eden's threads for that long, 8 s into the steps, for
#   tools/analysis/lateframes.py] [STEPS="edenpad.sh steps", standing for 30 s if not set] sh kdiag2.sh <label> [prop=value | cfg.<key>=value ...] (props under debug.mesa.panvk.; cfg: a
#   line of Eden's config.ini for this run). g2.pass.prof=1: GPU time of every pass, read with tools/analysis/pprof.py
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; F=/storage/emulated/0/Android/data/$P/files; C=$R/sgtotk/krun; mkdir -p $C; cd $R
[ $(sh touched.sh) -ge 60 ] || { echo touched; exit 4; }
l=$1; shift
timeout 20 am force-stop $P; sleep 2
CF=$F/config/config.ini; KEEP=eden/config.kb; keys=; G=/sys/class/devfreq/gpufreq_core; lo=$(tr ' ' '\n' < $G/available_frequencies | grep . | sort -n | head -1); hi=$(tr ' ' '\n' < $G/available_frequencies | grep . | sort -n | tail -1)
[ -s $KEEP ] && { echo "$KEEP is there: a run was killed, look first"; exit 2; }
cp $CF $KEEP
line() { sed -e "s|^$1\\\\default=.*|$1\\\\default=$2|" -e "s|^$1=.*|$1=$3|" $CF > eden/cfg.kb; [ -s eden/cfg.kb ] && cat eden/cfg.kb > $CF; rm -f eden/cfg.kb; }
T=/sys/kernel/tracing/instances/g2; FT=/sys/kernel/tracing/instances/g2f
untrace() { for i in $T $FT; do [ -d $i ] && { echo 0 > $i/tracing_on; echo 0 > $i/events/enable; echo > $i/set_event_pid; rmdir $i; }; done; }
fin() { untrace; timeout 20 am force-stop $P; for k in $keys; do line $k "$(grep "^$k.default=" $KEEP | cut -d= -f2)" "$(grep "^$k=" $KEEP | cut -d= -f2)"; done
  cmp $KEEP $CF && rm -f $KEEP; [ -n "$PIN" ] && { pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq; }
  for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done; echo KDIAG_DONE; }
trap fin EXIT; trap 'exit 4' INT TERM HUP
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
L=$F/g2ev.log; rm -f $L; touch $L; chown $(stat -c %u:%g $F) $L; chmod 660 $L; chcon $(ls -Z $F/config/config.ini | cut -d' ' -f1) $L
setprop debug.mesa.panvk.g2.diagnostics 1; setprop debug.mesa.panvk.g2.trace.file $L; setprop debug.mesa.panvk.g2.trace.after.s 100000
for kv in "$@"; do case $kv in cfg.*) k=${kv#cfg.}; k=${k%%=*}; keys="$keys $k"; line $k false ${kv#*=};; *) setprop debug.mesa.panvk.${kv%%=*} ${kv#*=};; esac; done
[ -n "$PIN" ] && (sh pinfreq.sh 1593600000 200 > /dev/null 2>&1 &)
echo "#### $l $(date +%T) props: $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"
sh edenrun.sh $l kirby-forgotten-land.nsp 45 | tail -1
sh edenpad.sh A wait:25 > /dev/null
grep -E 'ubopush|bdapush|image ' $L > $C/$l-load.log; : > $L
if [ -n "$SCHED" ]; then
  p=$(pidof $P); mkdir -p $T $FT; for i in $T $FT; do echo mono > $i/trace_clock; done; echo 16384 > $T/buffer_size_kb; echo 256 > $FT/buffer_size_kb # per CPU
  echo $(ls /proc/$p/task) > $T/set_event_pid; echo 1 > $FT/events/power/cpu_frequency/enable; for e in sched_switch sched_waking; do echo 1 > $T/events/sched/$e/enable; done
  (sleep 8; echo 1 > $FT/tracing_on; echo 1 > $T/tracing_on; sleep $SCHED; echo 0 > $T/tracing_on; echo 0 > $FT/tracing_on) &
fi
sh edenplay.sh $l-still ${STEPS:-wait:30} | grep -E 'averageFPS|clock|faults'
cp $L $C/$l-ev.log; : > $L
if [ -n "$SCHED" ]; then
  grep -v '^#' $T/trace | gzip > $C/$l-sched.txt.gz; grep -v '^#' $FT/trace | gzip > $C/$l-freq.txt.gz
  for d in /proc/$p/task/*; do echo "${d##*/} $(cat $d/comm)"; done | gzip > $C/$l-comm.txt.gz; ls -la $C/$l-*.gz; untrace
fi
grep -E 'recstat (waitwhy|vttrack|cftrack|merge)|irdstat|bufwstat' $C/$l-ev.log | tail -12 | cut -c1-900
