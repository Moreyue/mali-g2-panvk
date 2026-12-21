#!/system/bin/sh
# chain416: exp298 (exp295; PANVK_G2_VT_TRACK bit 10, 1024 (bit 9 is the unsafe no-flush one): the draws a command buffer records before its vertex/tiler
# subqueue has waited for earlier work list the buffers they read, and at submission only earlier fragment / compute
# work that wrote those holds it back, not work that wrote any buffer alive; trackhit / trackfsw diagnostic lines).
# vulkan_vtdep with 1250 (226 + bit 10) alone, cut, each piece on its own; regression with 1250 and the record thread on;
# one diagnostic run at 监视堡 with 1507 (483 + bit 10): g2 carry lines (reads_ahead: command buffers that went ahead
# only through bit 10), trackhit lines (which subqueue, binding, read range and entry of the written list a vertex
# shader or vertex buffer read hit), trackfsw lines (every 256th buffer a fragment shader writes); then, unless bit 10
# let next to nothing go ahead, TOTK at 监视堡 and 卡卡利科村 with 226 and 1250 in turns, two rounds, system governor.
# Diagnostics in sgtotk/c416, rates in sgtotk/c386. usage: sh chain416.sh
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c416; EV=/storage/emulated/0/Download/panvk-g2-driver-events.log
D=/storage/emulated/0/Download/panvk-regress; RT=debug.mesa.panvk.g2.record.thread; VT=debug.mesa.panvk.g2.vt.track
E=/storage/emulated/0/Android/data/com.totkrecompandroid/files; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN416_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
sh chain390.sh exp298 "1250 1250/1 1250/2" | sed 's/CHAIN390_DONE/vtdep done/'
[ "$(faults)" = 0 ] || { echo "faults $(faults), stop"; echo CHAIN416_DONE; exit 5; }
setprop $RT 2; setprop $VT 1250
REGRESS_SUITES="msaa tiles depthrb" sh regress.sh exp298 > /dev/null 2>&1
setprop $RT ""; setprop $VT ""
echo "exp298 1250 record thread 2: regress pass=$(grep -c PASS $D/exp298.txt) fail=$(grep -c FAIL $D/exp298.txt) faults $(faults)"
[ "$(faults)" = 0 ] || { echo CHAIN416_DONE; exit 5; }
rm -rf $C; mkdir -p $C
restore() { timeout 30 am force-stop com.totkrecompandroid; for p in framegen vt.track diagnostics; do setprop debug.mesa.panvk.g2.$p ""; done; rm -f $E/bench.ini $EV
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo "dmesg $(faults)"; }
trap 'restore; echo CHAIN416_DONE' EXIT; trap 'exit 4' INT TERM HUP
setprop debug.mesa.panvk.g2.framegen 0; setprop $VT 1507; setprop debug.mesa.panvk.g2.diagnostics 1
: > $EV; chmod 666 $EV
sed 's/^frame_rate = .*/frame_rate = unlocked/' $E/totkrecompandroid.ini > $E/bench.ini; chown $(stat -c %u:%g $E/totkrecompandroid.ini) $E/bench.ini; chmod 660 $E/bench.ini
cp $R/totk-save-out/base.sav $E/save-out-base/save_0/slot_00/progress.sav
t=$(date '+%m-%d %H:%M:%S.000'); GPU_PAGES=1441792; WARM=110; SAMP=40; SHOTS=" "; export GPU_PAGES WARM SAMP SHOTS
sh $R/totkworld.sh gov diag exp298 $C LARECOMP_SAVE_DIR=save-out-base,LARECOMP_SETTINGS=bench.ini,LARECOMP_UNLOCKED_FPS=120,LARECOMP_CUTSCENE_FPS30=0 2> /dev/null | grep -E 'fps_mean|clk'
logcat -d -T "$t" 2> /dev/null | grep 'g2 carry' | sed 's/^.*g2 carry/g2 carry/' > $C/carry.txt
grep -E 'trackhit|trackfsw|vttrack' $EV > $C/track.txt
echo "carry lines $(wc -l < $C/carry.txt), trackhit $(grep -c trackhit $C/track.txt), trackfsw $(grep -c trackfsw $C/track.txt)"
tail -3 $C/carry.txt; grep vttrack $C/track.txt | tail -2
ahead=$(tail -8 $C/carry.txt | sed -n 's/.*reads_ahead=\([0-9]*\).*/\1/p' | awk '{s+=$1} END {print s+0}')
restore; trap - EXIT
echo "reads_ahead over the last 8 lines: $ahead"
if [ "$ahead" -lt 200 ]; then echo "bit 10 lets next to nothing go ahead, no A/B"; echo CHAIN416_DONE; exit 0; fi
sh chain386.sh "exp298:2:g2.vt.track=226 exp298:2:g2.vt.track=1250" "base kakariko" 2 - | sed 's/CHAIN386_DONE/totk done/'
echo CHAIN416_DONE
