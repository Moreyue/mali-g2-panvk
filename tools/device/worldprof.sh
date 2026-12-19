#!/system/bin/sh
# simpleperf of TOTK's render thread inside the world, then (optionally) a chain. Built on totkworld.sh.
# usage: su -c sh worldprof.sh <label> <tag|vendor> <out dir> [LARECOMP_X=v,...]   (env: WARM, HZ = gov or Hz)
R=/data/local/tmp/mali-g2; l=${1:?label}; tag=${2:?tag}; C=${3:?out dir}; x=${4:-}
WARM=${WARM:-60}; mkdir -p $C
( sleep $((WARM + 26)); p=$(pidof com.totkrecompandroid)
  th=$(for d in /proc/$p/task/*; do echo "$(sed 's/.*) //' $d/stat | cut -d' ' -f12) ${d##*/}"; done | sort -rn | head -1 | cut -d' ' -f2)
  cat /proc/$p/maps | grep -E 'r-xp|r-x|mali0' > $C/$l-maps.txt
  simpleperf stat -t $th --duration 3 -e cpu-cycles,instructions,stalled-cycles-backend,cache-misses,task-clock > $C/$l-stat.txt 2>&1
  simpleperf record -t $th -e cpu-clock -f 4000 --call-graph fp --duration 8 -o $C/$l.perf > /dev/null 2>&1
  simpleperf report -i $C/$l.perf --sort dso 2>/dev/null | head -20 > $C/$l-dso.txt
  simpleperf report -i $C/$l.perf --sort dso,symbol 2>/dev/null | head -70 > $C/$l-sym.txt ) &
SAMP=${SAMP:-45} sh $R/totkworld.sh ${HZ:-gov} $l $tag $C $x
wait
