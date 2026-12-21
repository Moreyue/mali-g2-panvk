#!/system/bin/sh
# chain410: what limits 监视堡 now. exp292 as in TOTKDroid's slot (record thread on, its statistics logged), system
# governor, no frame cap (120), no 30 fps cutscene hold, no frame generation. Round 1 plain: GPU load (dynamic/util)
# next to the clocks, every thread's CPU time; round 2 the same with CPU profiles of the render thread and panvk-record
# (simpleperf, 6 s each at the same time), samples kept for tools/cpuprof_syms.py.
# usage: sh chain410.sh <tag> [place, default base (监视堡)]; ONLY=b skips round 1
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c410; E=/storage/emulated/0/Android/data/com.totkrecompandroid/files
FG=debug.mesa.panvk.g2.framegen; RT=debug.mesa.panvk.g2.record.thread; S=/storage/emulated/0/panvk
cd $R; tag=${1:?tag}; pl=${2:-base}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null || pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN410_DONE; exit 3; fi
[ -s $R/drv/$tag/libvulkan_panfrost.so ] || { echo "no driver"; echo CHAIN410_DONE; exit 2; }
[ -e $E/panvk.conf ] || [ -e $S/all.conf ] || [ -e $S/com.totkrecompandroid.conf ] && { echo "a panvk conf is there, stop"; echo CHAIN410_DONE; exit 7; }
[ -s /data/local/tmp/g2fg-gpulock.state ] && { echo "a GPU clock lock from the app is on, stop"; echo CHAIN410_DONE; exit 9; }
T0=$(cut -d. -f1 /proc/uptime); rm -rf $C; mkdir -p $C
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() { pkill -f 'simpleperf record'; timeout 30 am force-stop com.totkrecompandroid; setprop $FG ""; setprop $RT ""; rm -f $E/bench.ini $R/perf-c410-*.data
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo "dmesg $(faults)"; echo CHAIN410_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
setprop $FG 0; setprop $RT 6
sed 's/^frame_rate = .*/frame_rate = unlocked/' $E/totkrecompandroid.ini > $E/bench.ini; chown $(stat -c %u:%g $E/totkrecompandroid.ini) $E/bench.ini; chmod 660 $E/bench.ini
GPU_PAGES=1441792; WARM=110; SAMP=40; SHOTS=" "; MOVE=; export GPU_PAGES WARM SAMP SHOTS MOVE
prof() { # label
  sleep $((WARM + 22)); p=$(pidof com.totkrecompandroid); [ -n "$p" ] || return
  th=$(for d in /proc/$p/task/*; do echo "$(sed 's/.*) //' $d/stat | cut -d' ' -f12) ${d##*/}"; done | sort -rn | head -1 | cut -d' ' -f2)
  rt=$(for d in /proc/$p/task/*; do [ "$(cat $d/comm)" = panvk-record ] && echo ${d##*/}; done | head -1)
  echo "render $th $(cat /proc/$p/task/$th/comm), record $rt" > $C/$1-prof.txt
  simpleperf record -t $th -e cpu-clock -f 2000 --duration 6 -o $R/perf-c410-r.data > /dev/null 2>&1 &
  [ -n "$rt" ] && simpleperf record -t $rt -e cpu-clock -f 2000 --duration 6 -o $R/perf-c410-p.data > /dev/null 2>&1
  wait
  for k in r p; do [ -s $R/perf-c410-$k.data ] || continue
    simpleperf report -i $R/perf-c410-$k.data --sort dso --percent-limit 0.5 2> /dev/null > $C/$1-$k-dso.txt
    simpleperf report -i $R/perf-c410-$k.data --sort dso,symbol --percent-limit 0.2 2> /dev/null > $C/$1-$k-sym.txt
    simpleperf report-sample -i $R/perf-c410-$k.data 2> /dev/null | grep -E 'vaddr_in_file|file:' | gzip -c > $C/$1-$k-samples.txt.gz
    rm -f $R/perf-c410-$k.data; done; }
w() { # label profile
  cp $R/totk-save-out/$pl.sav $E/save-out-$pl/save_0/slot_00/progress.sav
  t=$(date '+%m-%d %H:%M:%S.000'); [ $2 = 1 ] && prof $1 &
  sh $R/totkworld.sh gov $1 $tag $C LARECOMP_SAVE_DIR=save-out-$pl,LARECOMP_SETTINGS=bench.ini,LARECOMP_UNLOCKED_FPS=120,LARECOMP_CUTSCENE_FPS30=0 2> /dev/null | grep -E 'fps_mean|clk|render|threads|WATCHDOG|exited'
  wait
  logcat -d -T "$t" 2> /dev/null | grep 'panvk record' | sed 's/^.*panvk record/record/' > $C/$1-rec.txt; tail -1 $C/$1-rec.txt
  grep -q totkrecomp $C/$1-focus.txt || { echo "$1: game not in front, stop"; exit 6; }
  [ "$(faults)" = 0 ] || { echo "fault in $1, stop"; exit 5; }
  for k in r p; do [ -s $C/$1-$k-dso.txt ] && { echo "$1 $k by library:"; grep -E '^ +[0-9.]+%' $C/$1-$k-dso.txt | head -8; }; done
  sleep 15; }
case ${ONLY:-ab} in *a*) w a 0;; esac
w b 1
