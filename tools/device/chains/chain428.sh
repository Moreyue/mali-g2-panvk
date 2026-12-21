#!/system/bin/sh
# chain428: TOTK with exp310 (exp306 with VT_TRACK bit 11 off by default, plus exp307-310: diagnostic counters, the BC
# transcoder's ranges and narrower barriers, push sets in UBO promotion and textureSize FAU, vkCmdFillBuffer's ranges)
# at VT_TRACK 226 (the default) and 2274 (226 + bit 11), exp295 (the driver in the TOTKDroid slot) as the baseline;
# 监视堡 and 卡卡利科村, two rounds, record thread 2, system governor, no frame cap, no frame generation. Then one
# diagnostic run on exp310 with 2274 (cftrack). usage: sh chain428.sh
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c428; EV=/storage/emulated/0/Download/panvk-g2-driver-events.log
E=/storage/emulated/0/Android/data/com.totkrecompandroid/files; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN428_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
sh chain386.sh "exp295:2 exp310:2 exp310:2:g2.vt.track=2274" "base kakariko" 2 - | sed 's/CHAIN386_DONE/totk done/'
if pidof com.totkrecompandroid io.github.freefrank.lostodyssey com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN428_DONE; exit 3; fi
[ "$(faults)" = 0 ] || { echo "faults $(faults), stop"; echo CHAIN428_DONE; exit 5; }
rm -rf $C; mkdir -p $C
restore() { timeout 30 am force-stop com.totkrecompandroid; for p in framegen vt.track diagnostics record.thread trace.after.s; do setprop debug.mesa.panvk.g2.$p ""; done; rm -f $E/bench.ini $EV
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo "dmesg $(faults)"; echo CHAIN428_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
setprop debug.mesa.panvk.g2.framegen 0; setprop debug.mesa.panvk.g2.record.thread 2; setprop debug.mesa.panvk.g2.vt.track 2274; setprop debug.mesa.panvk.g2.diagnostics 1; setprop debug.mesa.panvk.g2.trace.after.s 100000
: > $EV; chmod 666 $EV
sed 's/^frame_rate = .*/frame_rate = unlocked/' $E/totkrecompandroid.ini > $E/bench.ini; chown $(stat -c %u:%g $E/totkrecompandroid.ini) $E/bench.ini; chmod 660 $E/bench.ini
cp $R/totk-save-out/base.sav $E/save-out-base/save_0/slot_00/progress.sav
GPU_PAGES=1441792; WARM=110; SAMP=40; SHOTS=" "; export GPU_PAGES WARM SAMP SHOTS
sh $R/totkworld.sh gov diag exp310 $C LARECOMP_SAVE_DIR=save-out-base,LARECOMP_SETTINGS=bench.ini,LARECOMP_UNLOCKED_FPS=120,LARECOMP_CUTSCENE_FPS30=0 2> /dev/null | grep -E 'fps_mean|clk'
grep -E 'vttrack|cftrack|waitwhy|submitstat' $EV > $C/stats.txt; echo "stat lines $(wc -l < $C/stats.txt)"
grep -E 'cftrack' $C/stats.txt | tail -3; grep -E 'vttrack' $C/stats.txt | tail -4
