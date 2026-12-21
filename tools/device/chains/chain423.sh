#!/system/bin/sh
# chain423: exp301 (PANVK_G2_VT_TRACK defaults to 226 in every process, no package names; logcat says
# "panvk g2: vt.track=..." and "panvk g2: record.thread=..." once). With no property set: vulkan_vtdep alone, cut, each
# piece on its own, and the skip6 negative control; the synthetic regression with depth read-back; astccheck; TOTK
# once at 监视堡 to read the values back; then LOR at 979.2 MHz, default (now 226) against g2.vt.track=162 (its old
# default), two rounds. usage: sh chain423.sh
R=/data/local/tmp/mali-g2; D=/storage/emulated/0/Download/panvk-regress; E=/storage/emulated/0/Android/data/com.totkrecompandroid/files; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN423_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
t=$(date '+%m-%d %H:%M:%S.000')
sh chain390.sh exp301 "def def/1 def/2 skip6" | sed 's/CHAIN390_DONE/vtdep done/'
echo "vtdep read-back: $(logcat -d -T "$t" 2>/dev/null | grep -o 'panvk g2: vt.track=[0-9]* ([a-z]*)' | sort | uniq -c | tr '\n' ' ')"
[ "$(faults)" = 0 ] || { echo "faults $(faults), stop"; echo CHAIN423_DONE; exit 5; }
REGRESS_SUITES="msaa tiles depthrb" sh regress.sh exp301 > /dev/null 2>&1
echo "exp301 regress pass=$(grep -c PASS $D/exp301.txt) fail=$(grep -c FAIL $D/exp301.txt) faults $(faults)"; grep FAIL $D/exp301.txt | head -3
sh astccheck.sh exp301 > $R/astc423.txt 2>&1; grep FAIL $R/astc423.txt | head -3; tail -2 $R/astc423.txt | cut -c1-400; rm -f $R/astc423.txt
[ "$(faults)" = 0 ] || { echo CHAIN423_DONE; exit 5; }
# TOTK with no driver property at all (frame generation stays the app's default too): read the values back.
cp $R/totk-save-out/base.sav $E/save-out-base/save_0/slot_00/progress.sav
sed 's/^frame_rate = .*/frame_rate = unlocked/' $E/totkrecompandroid.ini > $E/bench.ini; chown $(stat -c %u:%g $E/totkrecompandroid.ini) $E/bench.ini; chmod 660 $E/bench.ini
t=$(date '+%m-%d %H:%M:%S.000'); GPU_PAGES=1441792; WARM=60; SAMP=20; SHOTS=" "; export GPU_PAGES WARM SAMP SHOTS
mkdir -p $R/sgtotk/c423; sh $R/totkworld.sh gov readback exp301 $R/sgtotk/c423 LARECOMP_SAVE_DIR=save-out-base,LARECOMP_SETTINGS=bench.ini,LARECOMP_UNLOCKED_FPS=120,LARECOMP_CUTSCENE_FPS30=0 2> /dev/null | grep fps_mean
timeout 30 am force-stop com.totkrecompandroid; rm -f $E/bench.ini
echo "TOTK read-back: $(logcat -d -T "$t" 2>/dev/null | grep -o 'panvk g2: [a-z.]*=[0-9]*[ (a-z)]*' | sort | uniq -c | tr '\n' ' ')"
echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ') faults $(faults)"
sh chain391.sh "exp301:979200000 exp301:979200000:g2.vt.track=162" 2 | sed 's/CHAIN391_DONE/lor done/'
echo "dmesg $(faults)"
echo CHAIN423_DONE
