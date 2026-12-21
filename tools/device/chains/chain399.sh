#!/system/bin/sh
# chain399: after chain398 (LSFG runs on our driver; under the governor the clocks differ too much to read its cost).
# GPU and DDR held (979.2 MHz): nothing (0), TOTKDroid's LSFG 2x flow 75 (l), our driver's generation (d) at Lookout
# Landing, for GPU cycles per game frame. Then Hyrule Field turning the camera under the governor, 0 / l / d, with a
# 4 s screen recording each, to see the generated frames. usage: sh chain399.sh <tag from exp260 on>
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c399; G=/sys/class/devfreq/gpufreq_core; DD=/sys/class/devfreq/ddr_devfreq
E=/storage/emulated/0/Android/data/com.totkrecompandroid/files; FG=debug.mesa.panvk.g2.framegen
cd $R; tag=${1:?tag}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null || pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN399_DONE; exit 3; fi
[ -s $E/Lossless.dll ] || { echo "no Lossless.dll in $E"; echo CHAIN399_DONE; exit 7; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq); T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() {
  timeout 30 am force-stop com.totkrecompandroid; pkill -f pinfreq.sh; pkill -f screenrecord; setprop $FG ""
  echo $hi > $G/max_freq; echo $lo > $G/min_freq; echo 9600000000 > $DD/max_freq; echo 836000000 > $DD/min_freq
  dumpsys SurfaceFlinger --timestats -disable > /dev/null
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"
  echo "dmesg $(faults)"; echo CHAIN399_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
mkdir -p $C; GPU_PAGES=1441792; WARM=110; SAMP=40; SHOTS=145; export GPU_PAGES WARM SAMP SHOTS
shown() { # label: frames SurfaceFlinger showed for the game's window during the sample
  ( sleep $WARM; dumpsys SurfaceFlinger --timestats -enable -clear > /dev/null
    sleep $SAMP; dumpsys SurfaceFlinger --timestats -dump > $C/$1-sf.txt 2> /dev/null; dumpsys SurfaceFlinger --timestats -disable > /dev/null ) & }
rec() { ( sleep $((WARM + 12)); screenrecord --time-limit 4 --bit-rate 20000000 $C/$1.mp4 ) & }
w() { # hz|gov label place framegen [move] [env] [record]
  cp $R/totk-save-out/$3.sav $E/save-out-$3/save_0/slot_00/progress.sav
  t=$(date '+%m-%d %H:%M:%S.000'); setprop $FG "$4"; shown $2; [ -n "$7" ] && rec $2
  MOVE=$5 sh $R/totkworld.sh $1 $2 $tag $C LARECOMP_SAVE_DIR=save-out-$3$6 2> /dev/null | grep -E 'fps_mean|clk|render thread|WATCHDOG'
  wait; setprop $FG ""
  grep -a '\[lsfg\]' $C/$2.log | sort | uniq -c | sort -rn | head -4
  logcat -d -T "$t" 2> /dev/null | grep 'panvk framegen' | sed 's/^.*panvk framegen/framegen/' > $C/$2-fg.txt; tail -2 $C/$2-fg.txt
  awk '/^layerName/ {k=/totkrecomp/} k && /^(totalFrames|droppedFrames|averageFPS)/' $C/$2-sf.txt | tr '\n' ' '; echo
  grep -q totkrecomp $C/$2-focus.txt || { echo "$2: game not in front, stop"; exit 6; }
  [ "$(faults)" = 0 ] || { echo "fault in $2, stop"; exit 5; }; sleep 15; }
L=,LARECOMP_LSFG=1,LARECOMP_LSFG_MULT=2,LARECOMP_LSFG_FLOW=75,LARECOMP_LSFG_DLL=$E/Lossless.dll
P=979200000; M=2400:RSTICK_RIGHT:60000
w $P p0 base 0; w $P pl base 0 "" $L; w $P pd base ""
w gov t0 plain 0 $M "" r; w gov tl plain 0 $M $L r; w gov td plain "" $M "" r
