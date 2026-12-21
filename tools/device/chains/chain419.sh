#!/system/bin/sh
# chain419: exp295 with diagnostics on, default VT_TRACK, one run at 监视堡: the "image" lines (format, type, tiling,
# usage, create flags, size, mips, layers, chosen modifier) of every image TOTKDroid creates, to see which textures end
# up LINEAR (compressed formats other than 4x4 blocks, or with BLOCK_TEXEL_VIEW_COMPATIBLE). Output in sgtotk/c419.
# usage: sh chain419.sh
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c419; EV=/storage/emulated/0/Download/panvk-g2-driver-events.log
E=/storage/emulated/0/Android/data/com.totkrecompandroid/files; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN419_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
rm -rf $C; mkdir -p $C
restore() { timeout 30 am force-stop com.totkrecompandroid; for p in framegen diagnostics; do setprop debug.mesa.panvk.g2.$p ""; done; rm -f $E/bench.ini $EV
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo "dmesg $(faults)"; }
trap 'restore; echo CHAIN419_DONE' EXIT; trap 'exit 4' INT TERM HUP
setprop debug.mesa.panvk.g2.framegen 0; setprop debug.mesa.panvk.g2.diagnostics 1
: > $EV; chmod 666 $EV
sed 's/^frame_rate = .*/frame_rate = unlocked/' $E/totkrecompandroid.ini > $E/bench.ini; chown $(stat -c %u:%g $E/totkrecompandroid.ini) $E/bench.ini; chmod 660 $E/bench.ini
cp $R/totk-save-out/base.sav $E/save-out-base/save_0/slot_00/progress.sav
GPU_PAGES=1441792; WARM=110; SAMP=20; SHOTS=" "; export GPU_PAGES WARM SAMP SHOTS
sh $R/totkworld.sh gov diag exp295 $C LARECOMP_SAVE_DIR=save-out-base,LARECOMP_SETTINGS=bench.ini,LARECOMP_UNLOCKED_FPS=120,LARECOMP_CUTSCENE_FPS30=0 2> /dev/null | grep -E 'fps_mean|clk'
grep 'image fmt=' $EV > $C/images.txt
echo "image lines $(wc -l < $C/images.txt), events log $(stat -c %s $EV) bytes"
