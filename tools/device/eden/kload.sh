#!/system/bin/sh
# Where the CPU time of loading a game goes: every thread of Eden sampled with call stacks from the start of the process. With a driver build that has not
# run before no shader comes from a cache (its build id is part of the key), as in a scene that is seen for the first time.
# usage: [ROM=<file>] [S=<seconds, 45>] sh kload.sh <label>   -> sgtotk/krun/<label>-calls.txt.gz (tools/cpuprof_calls.py), libraries and threads on stdout
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; C=$R/sgtotk/krun; mkdir -p $C; cd $R; l=$1; S=${S:-45}; f=$R/perf-kload.data
[ $(sh touched.sh) -ge 60 ] || { echo touched; exit 4; }
timeout 20 am force-stop $P; sleep 2
(i=0; while [ $i -lt 100 ] && [ -z "$(pidof $P)" ]; do sleep 0.1; i=$((i + 1)); done; simpleperf record -p $(pidof $P) --call-graph fp -e cpu-clock -f 500 --duration $S -o $f > $C/$l-rec.txt 2>&1) &
sh edenrun.sh $l ${ROM:-kirby-forgotten-land.nsp} $((S + 5)) | tail -1; wait
simpleperf report -i $f --sort dso --percent-limit 1 2> /dev/null | grep -E '^ +[0-9.]+%|Event count' | head -12
simpleperf report -i $f --sort comm --percent-limit 2 2> /dev/null | grep -E '^ +[0-9.]+%' | head -14
simpleperf report-sample --show-callchain -i $f 2> /dev/null | grep -E '^sample|thread_name|vaddr_in_file|file:' | gzip -c > $C/$l-calls.txt.gz; ls -la $C/$l-calls.txt.gz; rm -f $f
timeout 20 am force-stop $P; echo KLOAD_DONE
