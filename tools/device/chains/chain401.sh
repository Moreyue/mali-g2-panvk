#!/system/bin/sh
# chain401: after chain400, LSFG reading the swapchain's frames in place (exp285) instead of copying them in. Lookout
# Landing standing: in place at motion search 50%, copied in (PANVK_G2_LSFG_COPY=1) at 50%, in place at 25%. Hyrule Field
# turning the camera in place at 50% with a 4 s screen recording, to see that the generated frames still look right.
# System governor. usage: sh chain401.sh <tag from exp285 on>
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c401; G=/sys/class/devfreq/gpufreq_core; DD=/sys/class/devfreq/ddr_devfreq
E=/storage/emulated/0/Android/data/com.totkrecompandroid/files; FG=debug.mesa.panvk.g2.framegen; FL=debug.mesa.panvk.g2.lsfg.flow; CP=debug.mesa.panvk.g2.lsfg.copy
cd $R; tag=${1:?tag}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null || pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN401_DONE; exit 3; fi
[ -s $E/Lossless.dll ] || { echo "no Lossless.dll in $E"; echo CHAIN401_DONE; exit 7; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq); T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() {
  timeout 30 am force-stop com.totkrecompandroid; pkill -f pinfreq.sh; pkill -f screenrecord; setprop $FG ""; setprop $FL ""; setprop $CP ""
  echo $hi > $G/max_freq; echo $lo > $G/min_freq; echo 9600000000 > $DD/max_freq; echo 836000000 > $DD/min_freq
  dumpsys SurfaceFlinger --timestats -disable > /dev/null
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"
  echo "dmesg $(faults)"; echo CHAIN401_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
mkdir -p $C; GPU_PAGES=1441792; WARM=110; SAMP=40; SHOTS=145; export GPU_PAGES WARM SAMP SHOTS
shown() { # label: frames SurfaceFlinger showed for the game's window during the sample
  ( sleep $WARM; dumpsys SurfaceFlinger --timestats -enable -clear > /dev/null
    sleep $SAMP; dumpsys SurfaceFlinger --timestats -dump > $C/$1-sf.txt 2> /dev/null; dumpsys SurfaceFlinger --timestats -disable > /dev/null ) & }
rec() { ( sleep $((WARM + 12)); screenrecord --time-limit 4 --bit-rate 20000000 $C/$1.mp4 ) & }
w() { # label place framegen flow [move] [record] [copy]
  cp $R/totk-save-out/$2.sav $E/save-out-$2/save_0/slot_00/progress.sav
  t=$(date '+%m-%d %H:%M:%S.000'); setprop $FG "$3"; setprop $FL "$4"; setprop $CP "$7"; shown $1; [ -n "$6" ] && rec $1
  MOVE=$5 sh $R/totkworld.sh gov $1 $tag $C LARECOMP_SAVE_DIR=save-out-$2 2> /dev/null | grep -E 'fps_mean|clk|render thread|WATCHDOG'
  wait; setprop $FG ""; setprop $FL ""; setprop $CP ""
  logcat -d -T "$t" 2> /dev/null | grep -E 'panvk (framegen|lsfg)' | sed 's/^.*panvk /panvk /' > $C/$1-fg.txt
  grep -E 'lsfg|LSFG|swapchain [0-9]' $C/$1-fg.txt | sort | uniq -c | sort -rn | head -5; grep 'GPU' $C/$1-fg.txt | tail -3; grep 'frames/s' $C/$1-fg.txt | tail -1
  awk '/^layerName/ {k=/totkrecomp/} k && /^(totalFrames|droppedFrames|averageFPS)/' $C/$1-sf.txt | tr '\n' ' '; echo
  grep -q totkrecomp $C/$1-focus.txt || { echo "$1: game not in front, stop"; exit 6; }
  [ "$(faults)" = 0 ] || { echo "fault in $1, stop"; exit 5; }; sleep 15; }
M=2400:RSTICK_RIGHT:60000
w b5 base 5 50; w b5c base 5 50 "" "" 1; w b5q base 5 25
w t5 plain 5 50 $M r
