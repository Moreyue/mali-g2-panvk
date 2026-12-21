#!/system/bin/sh
# chain402: the G2 补帧 app's path end to end, without the app's root grant: write panvk.conf (PANVK_G2_FRAMEGEN=5,
# PANVK_G2_LSFG_FLOW=25) into TOTKDroid's folder the way the app does (cp, owner, mode 660, SELinux label of the
# folder), no debug.mesa properties, and check the driver reads it and runs LSFG. Lookout Landing standing, system
# governor; compare with chain401 b5q. Any panvk.conf there before is put back. usage: sh chain402.sh <tag from exp285 on>
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c402; D=/data/media/0/Android/data/com.totkrecompandroid/files
E=/storage/emulated/0/Android/data/com.totkrecompandroid/files
cd $R; tag=${1:?tag}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null || pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN402_DONE; exit 3; fi
[ -s $D/Lossless.dll ] || { echo "no Lossless.dll in $D"; echo CHAIN402_DONE; exit 7; }
for p in framegen lsfg.flow lsfg.copy lsfg.dll; do [ -z "$(getprop debug.mesa.panvk.g2.$p)" ] || { echo "debug.mesa.panvk.g2.$p is set, stop"; echo CHAIN402_DONE; exit 8; }; done
T0=$(cut -d. -f1 /proc/uptime); mkdir -p $C
[ -e $D/panvk.conf ] && cp -p $D/panvk.conf $C/panvk.conf.before
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() {
  timeout 30 am force-stop com.totkrecompandroid
  if [ -e $C/panvk.conf.before ]; then cp -p $C/panvk.conf.before $D/panvk.conf; else rm -f $D/panvk.conf; fi
  dumpsys SurfaceFlinger --timestats -disable > /dev/null
  echo "conf after: $(ls -lZ $D/panvk.conf 2>&1)"
  echo "dmesg $(faults)"; echo CHAIN402_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
printf 'PANVK_G2_FRAMEGEN=5\nPANVK_G2_LSFG_FLOW=25\n' > $C/panvk.conf.new
cp $C/panvk.conf.new $D/panvk.conf; chown $(stat -c %u:%g $D) $D/panvk.conf; chmod 660 $D/panvk.conf; chcon $(stat -c %C $D) $D/panvk.conf
echo "conf: $(ls -lZ $D/panvk.conf)"; echo "as the game sees it: $(ls -l $E/panvk.conf)"
GPU_PAGES=1441792; WARM=110; SAMP=40; SHOTS=145; export GPU_PAGES WARM SAMP SHOTS
( sleep $WARM; dumpsys SurfaceFlinger --timestats -enable -clear > /dev/null
  sleep $SAMP; dumpsys SurfaceFlinger --timestats -dump > $C/c5-sf.txt 2> /dev/null; dumpsys SurfaceFlinger --timestats -disable > /dev/null ) &
cp $R/totk-save-out/base.sav $E/save-out-base/save_0/slot_00/progress.sav
t=$(date '+%m-%d %H:%M:%S.000')
sh $R/totkworld.sh gov c5 $tag $C LARECOMP_SAVE_DIR=save-out-base 2> /dev/null | grep -E 'fps_mean|clk|render thread|WATCHDOG'
wait
logcat -d -T "$t" 2> /dev/null | grep -E 'panvk(:| framegen| lsfg)' | sed 's/^.*MESA *: //' > $C/c5-fg.txt
grep -E 'from /|lsfg|LSFG|swapchain [0-9]' $C/c5-fg.txt | sort | uniq -c | sort -rn | head -6; grep 'GPU' $C/c5-fg.txt | tail -2; grep 'frames/s' $C/c5-fg.txt | tail -1
awk '/^layerName/ {k=/totkrecomp/} k && /^(totalFrames|droppedFrames|averageFPS)/' $C/c5-sf.txt | tr '\n' ' '; echo
grep -q totkrecomp $C/c5-focus.txt || echo "c5: game not in front"
