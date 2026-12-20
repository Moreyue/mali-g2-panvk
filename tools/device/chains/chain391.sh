#!/system/bin/sh
# chain391: LOR's own frame rate with the 120 fps setting and what limits it: one line per run with the fps, clocks,
# threads, Xiaomi's frame cap and a counter capture; settings.ini and the driver library are restored at the end.
# usage: sh chain391.sh "<run> <run> ..." [rounds]
#   run: <tag>:<hz|gov>[:<key>=<value>...]; key is a settings.ini key (vsync=1, ambient_occlusion=0), or a driver
#   property suffix with a dot in it: g2.record.thread=6 -> debug.mesa.panvk.g2.record.thread, pan.g2.latency=7 ->
#   debug.mesa.pan.g2.latency. A pinned GPU clock also pins the top domain and holds the DDR at 9600.
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c391; DL=/storage/emulated/0/Download
P=io.github.freefrank.lostodyssey; S=/data/data/$P/files/config/settings.ini; B=$R/lor-settings.ini.c391
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core; T=/sys/class/devfreq/gpufreq_top
cd $R; RUNS=${1:?runs}; ROUNDS=${2:-1}
stop() { echo "$1"; echo CHAIN391_DONE; exit ${2:-3}; }
pgrep -f 'lorbench|totkab|totkbench|totkworld' > /dev/null && stop "another chain is running"
pidof $P com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null && stop "game running, stop"
for r in $RUNS; do [ -s $R/drv/${r%%:*}/libvulkan_panfrost.so ] || stop "no driver ${r%%:*}" 2; done
grep -q '^frame_rate=' $S && grep -q '^vsync=' $S || stop "settings.ini not as expected"
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || stop "backup mismatch"
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq); tlo=$(cat $T/min_freq); thi=$(cat $T/max_freq)
cp -p $S $B; PROPS=
restore() {
  timeout 30 am force-stop $P; for q in $PROPS; do setprop $q ""; done
  cat $B > $S; cmp -s $S $B && echo "settings.ini restored $(stat -c '%u %g %a' $S) $(grep '^frame_rate' $S)" || echo "SETTINGS RESTORE FAILED"
  cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || cat $R/lor-orig.so > $dd/libvulkan_panfrost.so
  cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so && echo "lib restored $(stat -c '%u %g %a' $dd/libvulkan_panfrost.so)" || echo "LIB RESTORE FAILED"
  pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq; echo $thi > $T/max_freq; echo $tlo > $T/min_freq
  echo 9600000000 > $DD/max_freq; echo 836000000 > $DD/min_freq
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo "dmesg $(faults)"; echo CHAIN391_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
rm -rf $C; mkdir -p $C; export LORSYS_OUT=$C LOR_SAMPLE_HOOK=$R/lorsys.sh LOR_CNT=1
sh unlocked.sh || exit 3
one() { # run round
  l=$(echo $1 | tr ':=' '--')-$2; set -- $(echo $1 | tr ':' ' '); tag=$1; hz=$2; shift 2
  ed="s/^frame_rate=.*/frame_rate=120/; s/^vsync=.*/vsync=0/; s/^automatic_updates=.*/automatic_updates=0/"; pr=
  for kv in "$@"; do case ${kv%%=*} in
    pan.*) pr="$pr debug.mesa.$kv";; *.*) pr="$pr debug.mesa.panvk.$kv";;
    *) grep -q "^${kv%%=*}=" $B || { echo "no setting ${kv%%=*}"; exit 2; }; ed="$ed; s/^${kv%%=*}=.*/$kv/";; esac; done
  for q in $pr; do PROPS="$PROPS ${q%%=*}"; done
  timeout 30 am force-stop $P; sed "$ed" $B > $R/lor-settings.ini.new; cat $R/lor-settings.ini.new > $S; rm -f $R/lor-settings.ini.new
  n0=$(stat -c %Y /data/tombstones); t=$(date '+%m-%d %H:%M:%S.000')
  if [ $hz = gov ]; then LOR_HZ=0 sh lorbench.sh $l $tag 60 40 $pr 2>&1 | tail -1
  else LOR_HZ=$hz LOR_TOP_HZ=$hz LOR_DDR=1 sh lorbench.sh $l $tag 60 40 $pr 2>&1 | tail -1; fi
  cat $C/$l-sys.txt; cp $DL/panvk-lor/$l-cnt.json $DL/panvk-lor/$l.log $C/ 2>/dev/null; cp $DL/panvk-lor/$l-end.png $C/ 2>/dev/null
  logcat -d -T "$t" 2>/dev/null | grep -E 'panvk record|g2 ' | tail -2
  rm -f $DL/panvk-lor/$l-*.png $DL/panvk-lor/$l-cnt.* $DL/panvk-lor/$l.log
  [ "$(stat -c %Y /data/tombstones)" = "$n0" ] || { echo "new tombstone in $l, stop"; exit 6; }
  [ "$(faults)" = 0 ] || { echo "fault in $l, stop"; exit 5; }
  sleep 10; }
k=1; while [ $k -le $ROUNDS ]; do for r in $RUNS; do one $r $k; done; k=$((k + 1)); done
