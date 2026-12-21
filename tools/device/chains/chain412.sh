#!/system/bin/sh
# chain412: what is left at 监视堡 on exp293. A: PANVK_G2_EARLY_VS default (8192) and 0 in turns, GPU 1593.6 MHz,
# DDR 5472 (about the governor's mean there), counters. B: one diagnostic run, system governor: PANVK_G2_VT_TRACK
# 226 + 1 (count the draws that still wait, recstat vttrack in the events log) + 256 (g2 carry lines in logcat).
# usage: sh chain412.sh
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c412; DL=/storage/emulated/0/Download; EV=$DL/panvk-g2-driver-events.log
E=/storage/emulated/0/Android/data/com.totkrecompandroid/files; cd $R
DDR=5472000000 sh chain386.sh "exp293:2 exp293:2:g2.early.vs=0" base 2 - 1593600000 | sed 's/CHAIN386_DONE/early done/'
if pidof com.totkrecompandroid io.github.freefrank.lostodyssey com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN412_DONE; exit 3; fi
rm -rf $C; mkdir -p $C
restore() { timeout 30 am force-stop com.totkrecompandroid; for p in framegen vt.track diagnostics; do setprop debug.mesa.panvk.g2.$p ""; done; rm -f $E/bench.ini $EV
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo CHAIN412_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
setprop debug.mesa.panvk.g2.framegen 0; setprop debug.mesa.panvk.g2.vt.track 483; setprop debug.mesa.panvk.g2.diagnostics 1
: > $EV; chmod 666 $EV
sed 's/^frame_rate = .*/frame_rate = unlocked/' $E/totkrecompandroid.ini > $E/bench.ini; chown $(stat -c %u:%g $E/totkrecompandroid.ini) $E/bench.ini; chmod 660 $E/bench.ini
cp $R/totk-save-out/base.sav $E/save-out-base/save_0/slot_00/progress.sav
t=$(date '+%m-%d %H:%M:%S.000'); GPU_PAGES=1441792; WARM=110; SAMP=40; SHOTS=" "; export GPU_PAGES WARM SAMP SHOTS
sh $R/totkworld.sh gov diag exp293 $C LARECOMP_SAVE_DIR=save-out-base,LARECOMP_SETTINGS=bench.ini,LARECOMP_UNLOCKED_FPS=120,LARECOMP_CUTSCENE_FPS30=0 2> /dev/null | grep -E 'fps_mean|clk'
logcat -d -T "$t" 2> /dev/null | grep 'g2 carry' | sed 's/^.*g2 carry/g2 carry/' > $C/carry.txt
grep -E 'vttrack|submitstat' $EV > $C/vttrack.txt; echo "carry lines $(wc -l < $C/carry.txt), vttrack lines $(wc -l < $C/vttrack.txt)"
tail -3 $C/carry.txt; grep vttrack $C/vttrack.txt | tail -3
