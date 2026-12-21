#!/system/bin/sh
# chain414: exp295 (exp294, and meta copies on the compute subqueue say what they write: memory to image, image to
# memory, image to image, memory to memory; before, each such dispatch counted as writing all of memory).
# vulkan_vtdep with the ximg cases (vkCmdCopyImageToBuffer into X; vkCmdCopyImage into an image that is no render
# target): 226 alone, cut, each piece on its own, skip6 (every case that can tell has to fail there, ximg ones too) and
# 18; the copy and ximg lines of one run with 226; regression with the record thread on; then TOTK at 监视堡 and
# 卡卡利科村, exp294 and exp295 in turns (one regression is enough: the record thread run covers both changes), system governor, no frame cap,
# no frame generation; last one diagnostic run on exp295 (which draws still wait, and why). usage: sh chain414.sh
R=/data/local/tmp/mali-g2; D=/storage/emulated/0/Download/panvk-regress; RT=debug.mesa.panvk.g2.record.thread
C=$R/sgtotk/c414; EV=/storage/emulated/0/Download/panvk-g2-driver-events.log
E=/storage/emulated/0/Android/data/com.totkrecompandroid/files; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN414_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
sh chain390.sh exp295 "226 226/1 226/2 skip6 18" | sed 's/CHAIN390_DONE/vtdep done/'
setprop debug.mesa.panvk.g2.vt.track 226
echo "226 lines: $(LD_LIBRARY_PATH=$LV timeout 300 $R/bin/vulkan_vtdep $R/drv/exp295/libvulkan_panfrost.so 6 20000 0 2> /dev/null | grep -E 'copy|ximg|RESULT' | tr '\n' ' ')"
setprop debug.mesa.panvk.g2.vt.track ""
[ "$(faults)" = 0 ] || { echo "faults $(faults), stop"; echo CHAIN414_DONE; exit 5; }
setprop $RT 2
REGRESS_SUITES="msaa tiles depthrb" sh regress.sh exp295 > /dev/null 2>&1
setprop $RT ""
echo "exp295 record thread 2: regress pass=$(grep -c PASS $D/exp295.txt) fail=$(grep -c FAIL $D/exp295.txt) faults $(faults)"
cp $D/exp295.txt $D/exp295-rt2.txt
[ "$(faults)" = 0 ] || { echo CHAIN414_DONE; exit 5; }
sh chain386.sh "exp294:2 exp295:2" "base kakariko" 2 - | sed 's/CHAIN386_DONE/totk done/'
if pidof com.totkrecompandroid io.github.freefrank.lostodyssey com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN414_DONE; exit 3; fi
rm -rf $C; mkdir -p $C
restore() { timeout 30 am force-stop com.totkrecompandroid; for p in framegen vt.track diagnostics; do setprop debug.mesa.panvk.g2.$p ""; done; rm -f $E/bench.ini $EV
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo "dmesg $(faults)"; echo CHAIN414_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
setprop debug.mesa.panvk.g2.framegen 0; setprop debug.mesa.panvk.g2.vt.track 483; setprop debug.mesa.panvk.g2.diagnostics 1
: > $EV; chmod 666 $EV
sed 's/^frame_rate = .*/frame_rate = unlocked/' $E/totkrecompandroid.ini > $E/bench.ini; chown $(stat -c %u:%g $E/totkrecompandroid.ini) $E/bench.ini; chmod 660 $E/bench.ini
cp $R/totk-save-out/base.sav $E/save-out-base/save_0/slot_00/progress.sav
t=$(date '+%m-%d %H:%M:%S.000'); GPU_PAGES=1441792; WARM=110; SAMP=40; SHOTS=" "; export GPU_PAGES WARM SAMP SHOTS
sh $R/totkworld.sh gov diag exp295 $C LARECOMP_SAVE_DIR=save-out-base,LARECOMP_SETTINGS=bench.ini,LARECOMP_UNLOCKED_FPS=120,LARECOMP_CUTSCENE_FPS30=0 2> /dev/null | grep -E 'fps_mean|clk'
logcat -d -T "$t" 2> /dev/null | grep 'g2 carry' | sed 's/^.*g2 carry/g2 carry/' > $C/carry.txt
grep -E 'vttrack|submitstat' $EV > $C/vttrack.txt; echo "carry lines $(wc -l < $C/carry.txt), vttrack lines $(wc -l < $C/vttrack.txt)"
tail -3 $C/carry.txt; grep vttrack $C/vttrack.txt | tail -4
