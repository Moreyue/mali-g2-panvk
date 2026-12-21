#!/system/bin/sh
# chain418: exp299 (exp298 with diagnostics only: trackhit / trackfsw lines no longer capped and kept past the 8 MB
# log limit; trackfsw also names the fragment shader and counts fragment-shaded draws). One diagnostic run at
# 监视堡 with 483 (226 + count + g2 carry lines), per-event lines only after 100 s, so the lines come from the scene
# rather than loading: how often fragment shaders write the guest heap, and which waits that causes.
# Output in sgtotk/c418. usage: sh chain418.sh
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c418; EV=/storage/emulated/0/Download/panvk-g2-driver-events.log
VT=debug.mesa.panvk.g2.vt.track; E=/storage/emulated/0/Android/data/com.totkrecompandroid/files; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN418_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
rm -rf $C; mkdir -p $C
restore() { timeout 30 am force-stop com.totkrecompandroid; for p in framegen vt.track diagnostics trace.after.s; do setprop debug.mesa.panvk.g2.$p ""; done; rm -f $E/bench.ini $EV
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo "dmesg $(faults)"; }
trap 'restore; echo CHAIN418_DONE' EXIT; trap 'exit 4' INT TERM HUP
setprop debug.mesa.panvk.g2.framegen 0; setprop $VT 483; setprop debug.mesa.panvk.g2.diagnostics 1
setprop debug.mesa.panvk.g2.trace.after.s 100
: > $EV; chmod 666 $EV
sed 's/^frame_rate = .*/frame_rate = unlocked/' $E/totkrecompandroid.ini > $E/bench.ini; chown $(stat -c %u:%g $E/totkrecompandroid.ini) $E/bench.ini; chmod 660 $E/bench.ini
cp $R/totk-save-out/base.sav $E/save-out-base/save_0/slot_00/progress.sav
t=$(date '+%m-%d %H:%M:%S.000'); GPU_PAGES=1441792; WARM=110; SAMP=40; SHOTS=" "; export GPU_PAGES WARM SAMP SHOTS
sh $R/totkworld.sh gov diag exp299 $C LARECOMP_SAVE_DIR=save-out-base,LARECOMP_SETTINGS=bench.ini,LARECOMP_UNLOCKED_FPS=120,LARECOMP_CUTSCENE_FPS30=0 2> /dev/null | grep -E 'fps_mean|clk'
logcat -d -T "$t" 2> /dev/null | grep 'g2 carry' | sed 's/^.*g2 carry/g2 carry/' > $C/carry.txt
grep -E 'trackhit|trackfsw|vttrack' $EV > $C/track.txt
echo "carry lines $(wc -l < $C/carry.txt), trackhit $(grep -c trackhit $C/track.txt), trackfsw $(grep -c trackfsw $C/track.txt)"
tail -2 $C/carry.txt; tail -1 $C/track.txt
