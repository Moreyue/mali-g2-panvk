#!/system/bin/sh
# chain391: LOR's own frame rate with the 120 fps setting and what limits it: one line per run with the fps, clocks,
# threads, Xiaomi's frame cap and a counter capture; settings.ini and the driver library are restored at the end.
# usage: sh chain391.sh "<run> <run> ..." [rounds]
#   run: <tag>:<hz|gov>[:<key>=<value>...]; key is a settings.ini key (vsync=1, ambient_occlusion=0), or a driver
#   property suffix with a dot in it: g2.record.thread=6 -> debug.mesa.panvk.g2.record.thread, pan.g2.latency=7 ->
#   debug.mesa.pan.g2.latency, or an environment variable of LOR: LO_DEPTH_ONLY_KEEP_COLOR=1 (needs exp272's
#   PANVK_G2_SETENV). win=1 measures what reaches the screen right after the save loads, second by second, with Xiaomi's
#   frame cap next to it (lorwin.sh; clocks are pinned only then; no counters). trace=1 writes the GPU time of every pass
#   (u_trace, read with tools/analysis/lorpasses.py); with win=1 only two seconds before the cap.
#   With win=1: sched=1 records one second of scheduler events, prime=cmd+main+g82 puts those threads on the prime cores.
#   K=1 stands for g2.wsi.storage=0, LO_DEPTH_ONLY_KEEP_COLOR=1 and g2.crc.bpp=8, A0=1 for ambient_occlusion=0 (file
#   names are limited to 255 characters). With g2.diagnostics=1 the last driver statistics go to <label>-stat.txt.
#   wide=1 gives LOR a 16:9 window through Android's per-app aspect ratio override, so "1080p" is 1920x1080 and not the
#   1920x1280 of the 3:2 screen. down=55|60|65|70 shrinks the window's buffers to that percentage (Android's per-app
#   downscaling); the display hardware enlarges them instead of LOR's last pass. turbo=<n> is the performance level Game Turbo keeps for LOR. Both are put back.
#   A pinned GPU clock also pins the top domain and holds the DDR at 9600. COOL=<millidegrees>: wait before every run
#   until the board sensor is below it (default 37000; Xiaomi caps the frame rate at 60 from 43.5 C on), and SOCCOOL the
#   SoC (thermal_zone0, default 42000): a hot SoC lowers the CPU limits and warms the board within seconds.
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c391; DL=/storage/emulated/0/Download; EV=$DL/panvk-g2-driver-events.log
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
cp -p $S $B; PROPS=; TK=gamebooster_perf_level_cross_process_$P; TV=$(settings get secure $TK)
wide() { # 1: 16:9 window, 0: as installed; then the size of its buffers in percent, 100: as installed
  am compat reset-all $P > /dev/null 2>&1
  dn=; case ${2:-100} in 55) dn=189970036;; 60) dn=176926771;; 65) dn=189969744;; 70) dn=176926829;; esac
  for id in $dn ${dn:+168419799}; do am compat enable $id $P > /dev/null; done
  [ $1 = 1 ] || return
  for id in 174042980 180326787; do am compat enable $id $P > /dev/null; done; am compat disable 203647190 $P > /dev/null; }
restore() {
  timeout 30 am force-stop $P; for q in $PROPS; do setprop $q ""; done; [ "$(fgapp)" = com.android.settings ] && input keyevent HOME
  wide 0; settings put secure $TK $TV; echo "game turbo level $(settings get secure $TK)"
  cat $B > $S; cmp -s $S $B && echo "settings.ini restored $(stat -c '%u %g %a' $S) $(grep '^frame_rate' $S)" || echo "SETTINGS RESTORE FAILED"
  cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || cat $R/lor-orig.so > $dd/libvulkan_panfrost.so
  cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so && echo "lib restored $(stat -c '%u %g %a' $dd/libvulkan_panfrost.so)" || echo "LIB RESTORE FAILED"
  pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq; echo $thi > $T/max_freq; echo $tlo > $T/min_freq
  echo 9600000000 > $DD/max_freq; echo 836000000 > $DD/min_freq
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo "dmesg $(faults)"; echo CHAIN391_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
rm -rf $C; mkdir -p $C; export LORSYS_OUT=$C LOR_SAMPLE_HOOK=$R/lorsys.sh LOR_CNT=1
sh unlocked.sh || exit 3
# The cooling waits with Settings in front: on the launcher the user's live wallpaper keeps the GPU busy (about 7 s of
# GPU time in 10 s, dumpsys gpu --gpuwork) and heats the tablet between runs.
# Only from the launcher, LOR or Settings: when the user has opened something else, the chain leaves it alone.
# COOLAPP=home waits on the launcher instead (the old behaviour).
fgapp() { dumpsys activity activities | grep -m1 topResumedActivity | grep -o -E '[a-z][a-z0-9_.]*/' | tr -d /; }
cool() { [ "${COOLAPP:-settings}" = settings ] && case $(fgapp) in com.miui.home|$P|com.android.settings) timeout 20 am start -W -a android.settings.SETTINGS > /dev/null 2>&1;; esac
  n=120; while { [ $(cat /sys/class/thermal/thermal_message/board_sensor_temp) -gt ${COOL:-37000} ] || [ $(cat /sys/class/thermal/thermal_zone0/temp) -gt ${SOCCOOL:-42000} ]; } && [ $n -gt 0 ]; do n=$((n - 1)); sleep 10; done
  echo "board $(cat /sys/class/thermal/thermal_message/board_sensor_temp) soc $(cat /sys/class/thermal/thermal_zone0/temp) after $(((120 - n) * 10)) s"; }
UT=/data/user/0/$P/files
one() { # run round
  l=$(echo $1 | tr ':=' '--')-$2; set -- $(echo $1 | tr ':' ' '); tag=$1; hz=$2; shift 2
  # the same run twice in one round: keep both sets of files (-r2, -r3, ...)
  [ -e $C/$l-sys.txt ] && { i=2; while [ -e $C/$l-r$i-sys.txt ]; do i=$((i + 1)); done; l=$l-r$i; }
  ed="s/^frame_rate=.*/frame_rate=120/; s/^vsync=.*/vsync=0/; s/^automatic_updates=.*/automatic_updates=0/"; pr=; ev=; tr=; win=; sc=; pm=; wd=0; dw=100; tb=$TV
  a=; for kv in "$@"; do case $kv in K=1) a="$a g2.wsi.storage=0 LO_DEPTH_ONLY_KEEP_COLOR=1 g2.crc.bpp=8";; A0=1) a="$a ambient_occlusion=0";; *) a="$a $kv";; esac; done
  for kv in $a; do case ${kv%%=*} in
    LO_*) ev="$ev;$kv";; win) win=1;; sched) sc=1;; prime) pm=$(echo ${kv#*=} | tr + ' ');; wide) wd=1;; down) dw=${kv#*=};; turbo) tb=${kv#*=};; trace) tr=1; pr="$pr debug.mesa.gpu.traces=print_csv debug.mesa.gpu.tracefile=$UT/ut-%p.csv";;
    pan.*) pr="$pr debug.mesa.$kv";; *.*) pr="$pr debug.mesa.panvk.$kv";;
    *) grep -q "^${kv%%=*}=" $B || { echo "no setting ${kv%%=*}"; exit 2; }; ed="$ed; s/^${kv%%=*}=.*/$kv/";; esac; done
  [ -n "$ev" ] && pr="$pr debug.mesa.panvk.g2.setenv=${ev#;}"
  for q in $pr; do PROPS="$PROPS ${q%%=*}"; done
  timeout 30 am force-stop $P; wide $wd $dw; settings put secure $TK $tb; sed "$ed" $B > $R/lor-settings.ini.new; cat $R/lor-settings.ini.new > $S; rm -f $R/lor-settings.ini.new
  case $a in *g2.diagnostics=1*) touch $EV; chmod 666 $EV;; esac
  cool; n0=$(stat -c %Y /data/tombstones); t=$(date '+%m-%d %H:%M:%S.000')
  if [ -n "$win" ]; then
    export LOR_PIN_LATE=1 LOR_MAP_HOOK=$R/lorwin.sh LOR_SAMPLE_HOOK= LOR_CNT=0 LORWIN_TRACE=${tr:+$UT} LORWIN_SCHED=$sc LORWIN_PRIME="$pm"; w="0 50"
  else export LOR_PIN_LATE=0 LOR_MAP_HOOK= LOR_SAMPLE_HOOK=$R/lorsys.sh LOR_CNT=1; w="60 40"; fi
  if [ $hz = gov ]; then LOR_HZ=0 sh lorbench.sh $l $tag $w $pr 2>&1 | tail -1
  else LOR_HZ=$hz LOR_TOP_HZ=$hz LOR_DDR=1 sh lorbench.sh $l $tag $w $pr 2>&1 | tail -1; fi
  cat $C/$l-sys.txt; cp $DL/panvk-lor/$l-cnt.json $DL/panvk-lor/$l.log $C/ 2>/dev/null; cp $DL/panvk-lor/$l-end.png $C/ 2>/dev/null
  logcat -d -T "$t" 2>/dev/null | grep -E 'panvk record|g2 carry' | tail -3 | sed 's/^.*MESA/MESA/'
  [ -f $EV ] && { cp $EV $C/$l-stat.txt; rm -f $EV; wc -l $C/$l-stat.txt; }
  if [ -n "$tr" ]; then f=$(ls -t $UT/ut-*.csv 2>/dev/null | head -1); echo "$l trace $(wc -c < "$f") bytes"; [ -n "$win" ] || { head -1 "$f"; tail -c 6000000 "$f"; } | gzip > $C/$l-trace.csv.gz; rm -f $UT/ut-*.csv; fi
  logcat -d -T "$t" 2>/dev/null | grep -E 'g2 setenv|panvk g2: ' | sed 's/^.*MESA/MESA/' | sort -u
  rm -f $DL/panvk-lor/$l-*.png $DL/panvk-lor/$l-cnt.* $DL/panvk-lor/$l.log
  [ "$(stat -c %Y /data/tombstones)" = "$n0" ] || { echo "new tombstone in $l, stop"; exit 6; }
  [ "$(faults)" = 0 ] || { echo "fault in $l, stop"; exit 5; }
  sleep 10; }
k=1; while [ $k -le $ROUNDS ]; do for r in $RUNS; do one $r $k; done; k=$((k + 1)); done
