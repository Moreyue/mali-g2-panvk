#!/system/bin/sh
# chain387: GPU time of every pass (LARECOMP_GPUPROF_AT, the GPU idle around each one) at the given places, after the
# exp257-exp259 shader fixes: at 1593 MHz and at 238.74 MHz, DDR 9600 both. Read with tools/totk_passes.py. Logs in
# sgtotk/c387/<place>-{hi,lo}.log. usage: sh chain387.sh <tag> ["<places>"]
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c387; G=/sys/class/devfreq/gpufreq_core; DD=/sys/class/devfreq/ddr_devfreq
E=/storage/emulated/0/Android/data/com.totkrecompandroid/files; FG=debug.mesa.panvk.g2.framegen
cd $R; tag=${1:?tag}; PLACES=${2:-base kakariko}
[ -s $R/drv/$tag/libvulkan_panfrost.so ] || { echo "no driver"; echo CHAIN387_DONE; exit 2; }
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null || pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN387_DONE; exit 3; fi
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq); T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() {
  timeout 30 am force-stop com.totkrecompandroid; pkill -f pinfreq.sh; setprop $FG ""
  echo $hi > $G/max_freq; echo $lo > $G/min_freq; echo 9600000000 > $DD/max_freq; echo 836000000 > $DD/min_freq
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo "gpu $(cat $G/min_freq) $(cat $G/max_freq) ddr $(cat $DD/min_freq) $(cat $DD/max_freq)"
  echo "dmesg $(faults)"; echo CHAIN387_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
rm -rf $C; mkdir -p $C; setprop $FG 0; DDR=9600000000; export DDR
w() { # hz label place warm
  cp $R/totk-save-out/$3.sav $E/save-out-$3/save_0/slot_00/progress.sav
  GPU_PAGES=1441792 WARM=$4 SAMP=30 SHOTS=" " MOVE= sh $R/totkworld.sh $1 $2 $tag $C LARECOMP_SAVE_DIR=save-out-$3,LARECOMP_GPUPROF_AT=2300:2310,LARECOMP_GPUPROF_DRAWS=1 2> /dev/null | grep -E 'fps_mean|clk|WATCHDOG|early'
  echo "$2 profiled frames $(grep -c '\[gpuprof\].* marks' $C/$2.log) faults $(faults)"
  grep -q totkrecomp $C/$2-focus.txt || { echo "$2: game not in front, stop"; exit 6; }
  [ "$(faults)" = 0 ] || exit 5; sleep 10; }
for p in $PLACES; do w 1593600000 $p-hi $p 110; w 238740000 $p-lo $p 150; done
