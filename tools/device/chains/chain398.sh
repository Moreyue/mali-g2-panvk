#!/system/bin/sh
# chain398: can Lossless Scaling's frame generation (LSFG, the user's own Lossless.dll) run on our driver, and at what
# cost? TOTKDroid already carries LSFG (lsfg/, GPL) and reads the DLL from its data folder, so this needs no code: the
# same place with nothing (0), with TOTKDroid's LSFG 2x at flow 75 and our driver's generation off (l), and with our
# driver's generation as TOTKDroid has it by default (d). System governor, Lookout Landing and Hyrule Field.
# usage: sh chain398.sh <tag from exp260 on>
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c398; G=/sys/class/devfreq/gpufreq_core; DD=/sys/class/devfreq/ddr_devfreq
E=/storage/emulated/0/Android/data/com.totkrecompandroid/files; FG=debug.mesa.panvk.g2.framegen
cd $R; tag=${1:?tag}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null || pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN398_DONE; exit 3; fi
[ -s $E/Lossless.dll ] || { echo "no Lossless.dll in $E"; echo CHAIN398_DONE; exit 7; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq); T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() {
  timeout 30 am force-stop com.totkrecompandroid; pkill -f pinfreq.sh; setprop $FG ""
  echo $hi > $G/max_freq; echo $lo > $G/min_freq; echo 9600000000 > $DD/max_freq; echo 836000000 > $DD/min_freq
  dumpsys SurfaceFlinger --timestats -disable > /dev/null
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"
  echo "dmesg $(faults)"; echo CHAIN398_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
mkdir -p $C; GPU_PAGES=1441792; WARM=110; SAMP=40; SHOTS=145; export GPU_PAGES WARM SAMP SHOTS
shown() { # label: frames SurfaceFlinger showed for the game's window during the sample
  ( sleep $WARM; dumpsys SurfaceFlinger --timestats -enable -clear > /dev/null
    sleep $SAMP; dumpsys SurfaceFlinger --timestats -dump > $C/$1-sf.txt 2> /dev/null; dumpsys SurfaceFlinger --timestats -disable > /dev/null ) & }
w() { # label place framegen [env]
  cp $R/totk-save-out/$2.sav $E/save-out-$2/save_0/slot_00/progress.sav
  t=$(date '+%m-%d %H:%M:%S.000'); setprop $FG $3; shown $1
  sh $R/totkworld.sh gov $1 $tag $C LARECOMP_SAVE_DIR=save-out-$2$4 2> /dev/null | grep -E 'fps_mean|clk|render thread|WATCHDOG'
  wait; setprop $FG ""
  grep -a '\[lsfg\]' $C/$1.log | sort | uniq -c | sort -rn | head -6
  logcat -d -T "$t" 2> /dev/null | grep 'panvk framegen' | sed 's/^.*panvk framegen/framegen/' > $C/$1-fg.txt; tail -2 $C/$1-fg.txt
  awk '/^layerName/ {k=/totkrecomp/} k && /^(totalFrames|droppedFrames|averageFPS)/' $C/$1-sf.txt | tr '\n' ' '; echo
  awk '/^layerName/ {k=/totkrecomp/} /^presentToPresent histogram/ {h=k; next} h {print; h=0}' $C/$1-sf.txt | tr ' ' '\n' | grep -v '=0$' | tr '\n' ' '; echo
  grep -q totkrecomp $C/$1-focus.txt || { echo "$1: game not in front, stop"; exit 6; }
  [ "$(faults)" = 0 ] || { echo "fault in $1, stop"; exit 5; }; sleep 15; }
L=,LARECOMP_LSFG=1,LARECOMP_LSFG_MULT=2,LARECOMP_LSFG_FLOW=75,LARECOMP_LSFG_DLL=$E/Lossless.dll
for p in base plain; do w $p-0 $p 0; w $p-l $p 0 $L; w $p-d $p ""; done
