#!/system/bin/sh
# chain372: TOTK outside the cave, vendor against our driver, on copies of the save moved by tools/totk_savepos.py
# (save-out-sky: first sky island, -base: Lookout Landing, -kakariko: Kakariko, -plain: Hyrule Field). Governor, the
# app's default settings, standing still; Lookout Landing also with the camera turning. usage: sh chain372.sh <tag>
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c372; G=/sys/class/devfreq/gpufreq_core; DD=/sys/class/devfreq/ddr_devfreq
E=/storage/emulated/0/Android/data/com.totkrecompandroid/files
cd $R; tag=${1:?tag}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null || pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN372_DONE; exit 3; fi
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() {
  timeout 30 am force-stop com.totkrecompandroid; pkill -f pinfreq.sh
  echo $hi > $G/max_freq; echo $lo > $G/min_freq; echo 9600000000 > $DD/max_freq; echo 836000000 > $DD/min_freq
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"
  echo "ddr $(cat $DD/min_freq) $(cat $DD/max_freq) gpu $(cat $G/max_freq) $(cat $G/min_freq)"
  echo "save $(md5sum $E/save/save_0/slot_00/progress.sav $R/totk-save-1219/save_0/slot_00/progress.sav | cut -c1-32 | uniq | wc -l) (1 = untouched)"
  echo "dmesg $(faults)"; echo CHAIN372_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
mkdir -p $C
w() { # label place tag [move]
  cp $R/totk-save-out/$2.sav $E/save-out-$2/save_0/slot_00/progress.sav
  [ $3 = vendor ] && WARM=150 || WARM=110
  GPU_PAGES=1441792 WARM=$WARM SAMP=40 SHOTS=$((WARM + 35)) MOVE=$4 sh $R/totkworld.sh gov $1 $3 $C LARECOMP_SAVE_DIR=save-out-$2 2> /dev/null | grep -v CotaRegion
  grep '\[vk\] t=' $C/$1.log | tail -2 | head -1 | cut -c1-330
  echo "$1 last mode: $(grep -E 'cutscene: presents|cutscene over' $C/$1.log | tail -1) faults $(faults)"
  grep -q totkrecomp $C/$1-focus.txt || { echo "$1: game not in front, stop"; exit 6; }; sleep 15; }
WARM=; export GPU_PAGES WARM SAMP SHOTS MOVE
for p in ${PLACES:-base kakariko plain sky}; do w v-$p $p vendor; w n-$p $p $tag; done
w v-base-turn base vendor 2400:RSTICK_RIGHT:60000
w n-base-turn base $tag 2400:RSTICK_RIGHT:60000
