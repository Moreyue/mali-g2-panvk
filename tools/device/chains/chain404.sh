#!/system/bin/sh
# chain404: as chain403 on exp288, which takes only PANVK_G2_FRAMEGEN and PANVK_G2_LSFG_FLOW from the shared folder;
# the conf also holds PANVK_G2_LSFG_COPY=1, which should be left alone (frames still read in place). From chain403:
# the G2 补帧 app without root: the app has written /storage/emulated/0/panvk/Lossless.dll and
# com.totkrecompandroid.conf (PANVK_G2_FRAMEGEN=5, PANVK_G2_LSFG_FLOW=25); nothing in TOTKDroid's own folder, no
# debug.mesa properties. TOTKDroid has all files access, so the driver inside it should read both. Lookout Landing
# standing, system governor; compare with chain402. usage: sh chain404.sh <tag from exp288 on>
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c404; S=/storage/emulated/0/panvk
E=/storage/emulated/0/Android/data/com.totkrecompandroid/files
cd $R; tag=${1:?tag}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null || pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN404_DONE; exit 3; fi
[ -s $S/Lossless.dll ] && [ -s $S/com.totkrecompandroid.conf ] || { echo "no Lossless.dll or conf in $S"; echo CHAIN404_DONE; exit 7; }
[ -e $E/panvk.conf ] && { echo "panvk.conf in the game's folder, stop"; echo CHAIN404_DONE; exit 7; }
for p in framegen lsfg.flow lsfg.copy lsfg.dll; do [ -z "$(getprop debug.mesa.panvk.g2.$p)" ] || { echo "debug.mesa.panvk.g2.$p is set, stop"; echo CHAIN404_DONE; exit 8; }; done
T0=$(cut -d. -f1 /proc/uptime); mkdir -p $C
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() { timeout 30 am force-stop com.totkrecompandroid; dumpsys SurfaceFlinger --timestats -disable > /dev/null; rm -f $C/*.png
  echo "dmesg $(faults)"; echo CHAIN404_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
echo "conf: $(cat $S/com.totkrecompandroid.conf | tr '\n' ' ')"
GPU_PAGES=1441792; WARM=110; SAMP=40; SHOTS=145; export GPU_PAGES WARM SAMP SHOTS
( sleep $WARM; dumpsys SurfaceFlinger --timestats -enable -clear > /dev/null
  sleep $SAMP; dumpsys SurfaceFlinger --timestats -dump > $C/c5-sf.txt 2> /dev/null; dumpsys SurfaceFlinger --timestats -disable > /dev/null ) &
cp $R/totk-save-out/base.sav $E/save-out-base/save_0/slot_00/progress.sav
t=$(date '+%m-%d %H:%M:%S.000')
sh $R/totkworld.sh gov c5 $tag $C LARECOMP_SAVE_DIR=save-out-base 2> /dev/null | grep -E 'fps_mean|clk|render thread|WATCHDOG'
wait
logcat -d -T "$t" 2> /dev/null | grep -E 'panvk(:| framegen| lsfg)' | sed 's/^.*MESA *: //' > $C/c5-fg.txt
grep -E ' from /|left alone|lsfg|LSFG|swapchain [0-9]' $C/c5-fg.txt | sort | uniq -c | sort -rn | head -8; grep 'GPU' $C/c5-fg.txt | tail -2; grep 'frames/s' $C/c5-fg.txt | tail -1
awk '/^layerName/ {k=/totkrecomp/} k && /^(totalFrames|droppedFrames|averageFPS)/' $C/c5-sf.txt | tr '\n' ' '; echo
grep -q totkrecomp $C/c5-focus.txt || echo "c5: game not in front"
