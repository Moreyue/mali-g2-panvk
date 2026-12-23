# Kirby CPU profile on the installed driver: relaunch, Continue, stand, then per-thread CPU over 4 s and
# simpleperf (6 s, at the same time) on the busiest N threads. Samples kept for tools/cpuprof_syms.py.
# usage: [CG=1] sh kprof.sh <label> [N, default 3] [prop=value...] (props under debug.mesa.panvk.)
# CG=1 records call stacks: <label>-<i>-calls.txt.gz for tools/cpuprof_calls.py (time per Vulkan command).
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; C=$R/sgtotk/krun; mkdir -p $C; cd $R
[ $(sh touched.sh) -ge 60 ] || { echo touched; exit 4; }
l=$1; shift; N=3; case "$1" in [0-9]*) N=$1; shift;; esac
timeout 20 am force-stop $P; sleep 2
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
for kv in "$@"; do setprop debug.mesa.panvk.${kv%%=*} ${kv#*=}; done
echo "#### $l $(date +%T) props: $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"
sh edenrun.sh $l kirby-forgotten-land.nsp 45 | tail -1
sh edenpad.sh A wait:25 > /dev/null
p=$(pidof $P); [ -n "$p" ] || { echo "no game"; exit 5; }
dumpsys activity activities 2> /dev/null | grep -m1 -E 'topResumedActivity|mResumedActivity' | grep -q $P || { echo "game not in front"; exit 6; }
ticks() { for d in /proc/$p/task/*; do s=$(sed 's/.*) //' $d/stat 2> /dev/null); set -- $s; echo "${d##*/} $(( ${12} + ${13} ))"; done; }
ticks > $C/$l-t0.txt; sleep 4; ticks > $C/$l-t1.txt
# busiest threads: ticks (1/100 s) over the 4 s, i.e. percent of one core = ticks / 4
awk 'NR==FNR {a[$1]=$2; next} ($1 in a) {print $2 - a[$1], $1}' $C/$l-t0.txt $C/$l-t1.txt | sort -rn | head -12 |
  while read n t; do echo "$((n * 100 / 400))% $t $(cat /proc/$p/task/$t/comm 2> /dev/null)"; done > $C/$l-threads.txt
cat $C/$l-threads.txt
i=0; for t in $(head -$N $C/$l-threads.txt | cut -d' ' -f2); do i=$((i + 1))
  simpleperf record -t $t ${CG:+--call-graph fp} -e cpu-clock -f 2000 --duration 6 -o $R/perf-kprof-$i.data > /dev/null 2>&1 & done; wait
i=0; for t in $(head -$N $C/$l-threads.txt | cut -d' ' -f2); do i=$((i + 1)); f=$R/perf-kprof-$i.data; [ -s $f ] || continue
  simpleperf report -i $f --sort dso --percent-limit 0.5 2> /dev/null > $C/$l-$i-dso.txt
  simpleperf report -i $f --sort dso,symbol --percent-limit 0.2 2> /dev/null > $C/$l-$i-sym.txt
  if [ -n "$CG" ]; then simpleperf report-sample --show-callchain -i $f 2> /dev/null | grep -E '^sample|vaddr_in_file|file:' | gzip -c > $C/$l-$i-calls.txt.gz
  else simpleperf report-sample -i $f 2> /dev/null | grep -E 'vaddr_in_file|file:' | gzip -c > $C/$l-$i-samples.txt.gz; fi; rm -f $f
  echo "thread $i ($t $(cat /proc/$p/task/$t/comm 2> /dev/null)) by library:"; grep -E '^ +[0-9.]+%' $C/$l-$i-dso.txt | head -6; done
sh edenplay.sh $l-still wait:8 | grep -E 'averageFPS|clock|faults'
