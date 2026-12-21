#!/system/bin/sh
# chain422: (1) exp300 in TOTK with diagnostics: the image lines again, to read back in the game which layout the
# 121-layer ASTC 8x8 array (fmt 172) and the ASTC 8x6 (fmt 169) get, and with which create flags; (2) the tiles and
# depth read-back cases of regress.sh on exp300 with the new bin/vulkan_tiles; (3) the same build at 监视堡, GPU
# 1593.6 MHz, DDR 5472 and 9600 in turns, two rounds each, full counters, to find which counters follow the position
# shader wait (12.4 -> 7.1 M in §33 was two different builds). Output in sgtotk/c422. usage: sh chain422.sh
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c422; EV=/storage/emulated/0/Download/panvk-g2-driver-events.log
D=/storage/emulated/0/Download/panvk-regress; E=/storage/emulated/0/Android/data/com.totkrecompandroid/files; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN422_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
rm -rf $C; mkdir -p $C
restore() { timeout 30 am force-stop com.totkrecompandroid; for p in framegen diagnostics; do setprop debug.mesa.panvk.g2.$p ""; done; rm -f $E/bench.ini $EV
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo "dmesg $(faults)"; }
trap 'restore; echo CHAIN422_DONE' EXIT; trap 'exit 4' INT TERM HUP
setprop debug.mesa.panvk.g2.framegen 0; setprop debug.mesa.panvk.g2.diagnostics 1
: > $EV; chmod 666 $EV
sed 's/^frame_rate = .*/frame_rate = unlocked/' $E/totkrecompandroid.ini > $E/bench.ini; chown $(stat -c %u:%g $E/totkrecompandroid.ini) $E/bench.ini; chmod 660 $E/bench.ini
cp $R/totk-save-out/base.sav $E/save-out-base/save_0/slot_00/progress.sav
GPU_PAGES=1441792; WARM=60; SAMP=10; SHOTS=" "; export GPU_PAGES WARM SAMP SHOTS
sh $R/totkworld.sh gov diag exp300 $C LARECOMP_SAVE_DIR=save-out-base,LARECOMP_SETTINGS=bench.ini,LARECOMP_UNLOCKED_FPS=120,LARECOMP_CUTSCENE_FPS30=0 2> /dev/null | grep -E 'fps_mean'
grep 'image fmt=' $EV > $C/images.txt
echo "image lines $(wc -l < $C/images.txt)"; grep -E 'image fmt=(169|171|172) ' $C/images.txt | sed 's/^.*image //'
restore; trap - EXIT
REGRESS_SUITES="tiles depthrb" sh regress.sh exp300 > /dev/null 2>&1
echo "exp300 tiles+depthrb with the new vulkan_tiles: pass=$(grep -c PASS $D/exp300.txt) fail=$(grep -c FAIL $D/exp300.txt) faults $(faults)"
grep FAIL $D/exp300.txt | head -3
for k in 1 2; do for ddr in 5472000000 9600000000; do
  DDR=$ddr sh chain386.sh "exp300:2" base 1 - 1593600000 | grep fps_mean | sed "s/^/ddr$ddr round$k /"
  for f in $R/sgtotk/c386/base-exp300-2-1*; do cp $f $C/$(basename $f | sed "s/base-exp300-2-1/ddr${ddr%000000}-$k/"); done
done; done
rm -f $C/*.png
echo "dmesg $(faults)"
echo CHAIN422_DONE
