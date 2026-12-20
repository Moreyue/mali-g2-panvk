#!/system/bin/sh
# chain382: driver frame generation outdoors, where the game does not hold 60 fps by itself: what it costs the game's own
# rate and how evenly the screen gets frames. Off (0) and as it is by default in TOTKDroid (d), system governor: Lookout
# Landing, Kakariko, Hyrule Field standing, Hyrule Field turning. Then the sky island without the frame cap: generation
# has to step aside, with the same rate as with it off. usage: sh chain382.sh <tag from exp260 on>
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c382; G=/sys/class/devfreq/gpufreq_core; DD=/sys/class/devfreq/ddr_devfreq
E=/storage/emulated/0/Android/data/com.totkrecompandroid/files; FG=debug.mesa.panvk.g2.framegen
cd $R; tag=${1:?tag}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null || pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN382_DONE; exit 3; fi
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq); T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() {
  timeout 30 am force-stop com.totkrecompandroid; pkill -f pinfreq.sh; setprop $FG ""; rm -f $E/bench.ini
  echo $hi > $G/max_freq; echo $lo > $G/min_freq; echo 9600000000 > $DD/max_freq; echo 836000000 > $DD/min_freq
  dumpsys SurfaceFlinger --timestats -disable > /dev/null
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"
  echo "dmesg $(faults)"; echo CHAIN382_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
mkdir -p $C; GPU_PAGES=1441792; WARM=110; SAMP=40; SHOTS=145; export GPU_PAGES WARM SAMP SHOTS MOVE
shown() { # label: frames SurfaceFlinger showed for the game's window during the sample
  ( sleep $WARM; dumpsys SurfaceFlinger --timestats -enable -clear > /dev/null
    sleep $SAMP; dumpsys SurfaceFlinger --timestats -dump > $C/$1-sf.txt 2> /dev/null; dumpsys SurfaceFlinger --timestats -disable > /dev/null ) & }
w() { # label place framegen [move] [env]
  cp $R/totk-save-out/$2.sav $E/save-out-$2/save_0/slot_00/progress.sav
  t=$(date '+%m-%d %H:%M:%S.000'); setprop $FG $3; shown $1
  MOVE=$4 sh $R/totkworld.sh gov $1 $tag $C LARECOMP_SAVE_DIR=save-out-$2$5 2> /dev/null | grep -E 'fps_mean|clk|render thread|WATCHDOG'
  wait; setprop $FG ""
  logcat -d -T "$t" 2> /dev/null | grep 'panvk framegen' | sed 's/^.*panvk framegen/framegen/' > $C/$1-fg.txt; grep -E 'holds|by itself' $C/$1-fg.txt | tail -4; tail -2 $C/$1-fg.txt
  awk '/^layerName/ {k=/totkrecomp/} k && /^(totalFrames|droppedFrames|averageFPS)/' $C/$1-sf.txt | tr '\n' ' '; echo
  awk '/^layerName/ {k=/totkrecomp/} /^presentToPresent histogram/ {h=k; next} h {print; h=0}' $C/$1-sf.txt | tr ' ' '\n' | grep -v '=0$' | tr '\n' ' '; echo
  grep -q totkrecomp $C/$1-focus.txt || { echo "$1: game not in front, stop"; exit 6; }
  [ "$(faults)" = 0 ] || { echo "fault in $1, stop"; exit 5; }; sleep 15; }
for p in base kakariko plain; do w $p-0 $p 0; w $p-d $p ""; done
w turn-0 plain 0 2400:RSTICK_RIGHT:60000; w turn-d plain "" 2400:RSTICK_RIGHT:60000
sed 's/^frame_rate = .*/frame_rate = unlocked/' $E/totkrecompandroid.ini > $E/bench.ini; chown $(stat -c %u:%g $E/totkrecompandroid.ini) $E/bench.ini; chmod 660 $E/bench.ini
u=,LARECOMP_SETTINGS=bench.ini,LARECOMP_UNLOCKED_FPS=120; w free-0 sky 0 "" $u; w free-d sky "" "" $u
