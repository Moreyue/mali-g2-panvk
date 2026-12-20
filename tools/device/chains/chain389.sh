#!/system/bin/sh
# chain389: the vertex shaders of the outdoor scenes for offline work: every NIR (PANVK_G2_DUMP_VS_LS=1), the binaries and
# how often each runs (PANVK_G2_VS_PROFILE), and what the vertex queue still waits for (recstat vttrack). Everything is
# compiled again, recording on the application's thread, no frame generation. Not for speed.
# usage: sh chain389.sh <tag from exp268 on> ["<places>"]
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c389; E=/storage/emulated/0/Android/data/com.totkrecompandroid/files; DL=/storage/emulated/0/Download
P=debug.mesa.panvk.g2; ALL="$P.vs.profile $P.fs.profile $P.dump.bin $P.dump.vs.ls $P.diagnostics $P.trace.after.s $P.framegen $P.record.thread"
EV=$DL/panvk-g2-driver-events.log; D="$DL/panvk-fsprof $DL/panvk-bin $DL/panvk-vsdump"
cd $R; tag=${1:?tag}; PLACES=${2:-base kakariko}; [ -s drv/$tag/libvulkan_panfrost.so ] || { echo "no driver"; echo CHAIN389_DONE; exit 2; }
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null || pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN389_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() { timeout 30 am force-stop com.totkrecompandroid; for p in $ALL; do setprop $p ""; done; rm -rf $D $EV
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo "dmesg $(faults)"; echo CHAIN389_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
rm -rf $C; mkdir -p $C
for pl in $PLACES; do
  rm -rf $D $EV; mkdir -p $D; chmod 777 $D
  setprop $P.framegen 0; setprop $P.record.thread 0; setprop $P.vs.profile 5; setprop $P.fs.profile 5; setprop $P.dump.bin 1
  setprop $P.dump.vs.ls 1; setprop $P.diagnostics 1; setprop $P.trace.after.s 150
  cp $R/totk-save-out/$pl.sav $E/save-out-$pl/save_0/slot_00/progress.sav
  GPU_PAGES=1441792 WARM=160 SAMP=40 SHOTS=" " MOVE= sh $R/totkworld.sh gov $pl $tag $C LARECOMP_SAVE_DIR=save-out-$pl,LARECOMP_VK_NO_PIPELINE_CACHE=1 2> /dev/null | grep -E 'fps_mean|clk|WATCHDOG|exited'
  for p in $ALL; do setprop $p ""; done
  grep 'vttrack' $EV 2> /dev/null | tail -20 > $C/$pl-vttrack.txt; tail -1 $C/$pl-vttrack.txt | cut -c1-600
  echo "$pl nir $(ls $DL/panvk-vsdump | wc -l) bins $(ls $DL/panvk-bin | wc -l) prof $(ls $DL/panvk-fsprof | tr '\n' ' ') faults $(faults)"
  tar -czf $C/$pl.tgz -C $DL panvk-fsprof panvk-bin panvk-vsdump; ls -la $C/$pl.tgz
  grep -q totkrecomp $C/$pl-focus.txt || { echo "$pl: game not in front, stop"; exit 6; }
  [ "$(faults)" = 0 ] || { echo "fault in $pl, stop"; exit 5; }; sleep 10
done
