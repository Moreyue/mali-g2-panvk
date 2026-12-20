#!/system/bin/sh
# chain383: how far from a steady 60 fps the outdoor places are. When it misses, the game itself asks for 30 fps now and
# then ([pace] present interval 2, "cutscene: presents held at 30 fps"), which may hide part of the rate. Here the frame
# cap is 120 and the 30 fps hold is off (LARECOMP_CUTSCENE_FPS30=0, measurement only). gov = system governor, ddr = only
# the DDR held at 9600, pin = GPU 1593 MHz and DDR 9600.
# usage: sh chain383.sh <tag> [places]; a label is <place>-<gov|ddr|pin>
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c383; G=/sys/class/devfreq/gpufreq_core; DD=/sys/class/devfreq/ddr_devfreq
E=/storage/emulated/0/Android/data/com.totkrecompandroid/files; FG=debug.mesa.panvk.g2.framegen
cd $R; tag=${1:?tag}; PLACES=${2:-base kakariko plain}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null || pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN383_DONE; exit 3; fi
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq); T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() {
  timeout 30 am force-stop com.totkrecompandroid; pkill -f pinfreq.sh; setprop $FG ""; rm -f $E/bench.ini
  echo $hi > $G/max_freq; echo $lo > $G/min_freq; echo 9600000000 > $DD/max_freq; echo 836000000 > $DD/min_freq
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo "dmesg $(faults)"; echo CHAIN383_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
mkdir -p $C; setprop $FG 0; GPU_PAGES=1441792; WARM=110; SAMP=40; SHOTS=" "; MOVE=; export GPU_PAGES WARM SAMP SHOTS MOVE
sed 's/^frame_rate = .*/frame_rate = unlocked/' $E/totkrecompandroid.ini > $E/bench.ini; chown $(stat -c %u:%g $E/totkrecompandroid.ini) $E/bench.ini; chmod 660 $E/bench.ini
w() { # place gov|ddr|pin
  l=$1-$2; hz=gov; [ $2 = pin ] && hz=1593600000
  [ $2 = ddr ] && { sh pinfreq.sh 9600000000 155 0 $DD > /dev/null 2>&1 & }
  cp $R/totk-save-out/$1.sav $E/save-out-$1/save_0/slot_00/progress.sav
  DDR=9600000000 sh $R/totkworld.sh $hz $l $tag $C LARECOMP_SAVE_DIR=save-out-$1,LARECOMP_SETTINGS=bench.ini,LARECOMP_UNLOCKED_FPS=120,LARECOMP_CUTSCENE_FPS30=0$X 2> /dev/null | grep -E 'fps_mean|clk|render|threads|WATCHDOG'
  grep '^\[vk\] t=' $C/$l.log | tail -2 | head -1 | cut -c1-250; echo "$l interval 2 set $(grep -c 'present interval to 2' $C/$l.log) times"
  grep -q totkrecomp $C/$l-focus.txt || { echo "$l: game not in front, stop"; exit 6; }
  [ "$(faults)" = 0 ] || { echo "fault in $l, stop"; exit 5; }; sleep 15; }
for p in $PLACES; do w $p gov; [ $p = base ] && w $p ddr; w $p pin; done
