#!/system/bin/sh
# chain386: the game's own rate with several drivers and settings, taken in turns so that heat is spread evenly. No
# frame cap, no 30 fps hold, no frame generation; system governor. Each variant is <tag>[:<record thread mode>[:<prop
# suffix>=<value>...]], e.g. exp264:6:g2.foo=1 (PANVK_G2_FOO) or exp268:0:pan.g2.latency=23 (PAN_G2_LATENCY). The first round takes a screenshot of each.
# SHOTS1="100 120 140": screenshots at these seconds in every round instead.
# usage: sh chain386.sh "<variant> <variant> ..." ["<places>"] [rounds] ["regress" to run the regression on each tag first, or the tags to run it on, else -] [GPU hz:
# pinned, with the DDR at 9600 or $DDR] ; counters in <label>-cnt1..5.json
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c386; E=/storage/emulated/0/Android/data/com.totkrecompandroid/files
FG=debug.mesa.panvk.g2.framegen; RT=debug.mesa.panvk.g2.record.thread; D=/storage/emulated/0/Download/panvk-regress
cd $R; VARS=${1:?variants}; PLACES=${2:-base}; ROUNDS=${3:-2}; HZ=${5:-gov}; export DDR=${DDR:-9600000000}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null || pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN386_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime); PROPS=
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
G=/sys/class/devfreq/gpufreq_core; DD=/sys/class/devfreq/ddr_devfreq; lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
restore() {
  pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq; echo 9600000000 > $DD/max_freq; echo 836000000 > $DD/min_freq
  timeout 30 am force-stop com.totkrecompandroid; setprop $FG ""; setprop $RT ""; for p in $PROPS; do setprop $p ""; done; rm -f $E/bench.ini
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo "dmesg $(faults)"
  for p in $PLACES; do awk -v p=$p '$1==p {n[$2]++; s[$2]+=$3; l[$2]=l[$2]" "$3} END {for(v in n) printf "%s %s mean %.2f:%s\n",p,v,s[v]/n[v],l[v]}' $C/sum.txt | sort; done
  echo CHAIN386_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
rm -rf $C; mkdir -p $C; : > $C/sum.txt
for v in $VARS; do [ -s $R/drv/${v%%:*}/libvulkan_panfrost.so ] || { echo "no driver ${v%%:*}"; exit 2; }; done
case "$4" in regress) RT_TAGS=$(for v in $VARS; do echo ${v%%:*}; done | sort -u);; exp*) RT_TAGS=$4;; *) RT_TAGS=;; esac
for t in $RT_TAGS; do
  REGRESS_SUITES="msaa tiles depthrb" sh regress.sh $t > /dev/null 2>&1
  echo "$t regress pass=$(grep -c PASS $D/$t.txt) fail=$(grep -c FAIL $D/$t.txt) faults $(faults)"; [ "$(faults)" = 0 ] || exit 5; done
setprop $FG 0; GPU_PAGES=1441792; WARM=110; SAMP=40; MOVE=; export GPU_PAGES WARM SAMP SHOTS MOVE
sed 's/^frame_rate = .*/frame_rate = unlocked/' $E/totkrecompandroid.ini > $E/bench.ini; chown $(stat -c %u:%g $E/totkrecompandroid.ini) $E/bench.ini; chmod 660 $E/bench.ini
w() { # place variant round
  cp $R/totk-save-out/$1.sav $E/save-out-$1/save_0/slot_00/progress.sav
  l=$1-$(echo $2 | tr ':=' '-_')-$3; tag=${2%%:*}; set -- $1 "$2" $3 $(echo "$2" | tr ':' ' ' | cut -d' ' -f2-)
  [ "$4" = "$tag" ] && m=0 || m=$4
  setprop $RT ${m:-0}; pl=$1; v=$2; k=$3; shift 3; [ $# -gt 0 ] && shift; ps=
  for kv in "$@"; do case $kv in pan.*) q=debug.mesa.${kv%%=*};; *) q=debug.mesa.panvk.${kv%%=*};; esac; setprop $q ${kv#*=}; ps="$ps $q"; PROPS="$PROPS $q"; done # q, not p: p is the caller's place
  t=$(date '+%m-%d %H:%M:%S.000'); SHOTS=${SHOTS1:-" "}; [ $k = 1 ] && SHOTS=${SHOTS1:-145}
  sh $R/totkworld.sh $HZ $l $tag $C LARECOMP_SAVE_DIR=save-out-$pl,LARECOMP_SETTINGS=bench.ini,LARECOMP_UNLOCKED_FPS=120,LARECOMP_CUTSCENE_FPS30=0 2> /dev/null | grep -E 'fps_mean|clk|render|threads|WATCHDOG|exited' | tee $C/$l-out.txt
  f=$(grep -o 'fps_mean=[0-9.]*' $C/$l-out.txt | cut -d= -f2); echo "$pl $v ${f:-0}" >> $C/sum.txt
  logcat -d -T "$t" 2> /dev/null | grep 'panvk record' | sed 's/^.*panvk record/record/' > $C/$l-rec.txt; tail -1 $C/$l-rec.txt
  setprop $RT ""; for q in $ps; do setprop $q ""; done
  grep -q totkrecomp $C/$l-focus.txt || { echo "$l: game not in front, stop"; exit 6; }
  [ "$(faults)" = 0 ] || { echo "fault in $l, stop"; exit 5; }; sleep 15; }
k=1; while [ $k -le $ROUNDS ]; do for p in $PLACES; do for v in $VARS; do w $p $v $k; done; done; k=$((k + 1)); done
