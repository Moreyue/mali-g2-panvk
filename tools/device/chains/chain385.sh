#!/system/bin/sh
# chain385: profiles for the driver build (driver/android/pgo). <tag> is a driver built with PGO=generate. TOTK at
# Lookout Landing, Kakariko and Hyrule Field, and LOR: from the start to the place (load-*), then 40 s there. The counts
# go to sgtotk/c385/*.profraw. usage: [NOLOR=1: only TOTK, LOR is not touched at all] sh chain385.sh <tag> [record thread mode, default 0]
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c385; PG=debug.mesa.panvk.g2.pgo; FG=debug.mesa.panvk.g2.framegen; RT=debug.mesa.panvk.g2.record.thread
X=/storage/emulated/0/Android/data; E=$X/com.totkrecompandroid/files; L=io.github.freefrank.lostodyssey
cd $R; tag=${1:?tag}; mode=${2:-0}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null || pidof $L com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN385_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
[ -n "$NOLOR" ] || dd=/data/user/0/$L/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$L/shared_prefs/gpu_driver.xml | sed 's/.*>//')
restore() {
  timeout 30 am force-stop com.totkrecompandroid; setprop $PG ""; setprop $FG ""; setprop $RT ""; rm -f $E/pgo-*.profraw
  if [ -z "$NOLOR" ]; then timeout 30 am force-stop $L; rm -f $X/$L/files/pgo-*.profraw $R/pgohook.sh
  cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || cat $R/lor-orig.so > $dd/libvulkan_panfrost.so
  cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so && echo "lib restored" || echo "LIB RESTORE FAILED"; fi
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo "dmesg $(faults)"; ls -la $C/*.profraw | awk '{print $5, $NF}'; echo CHAIN385_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
rm -rf $C; mkdir -p $C
take() { # files dir of the app, label, seconds: what ran until now, then the next seconds
  setprop $PG write:$1/pgo-load.profraw; sleep 4; mv $1/pgo-load.profraw $C/load-$2.profraw
  setprop $PG reset; sleep $3; setprop $PG write:$1/pgo-run.profraw; sleep 4; mv $1/pgo-run.profraw $C/$2.profraw; setprop $PG ""; }
setprop $FG 0; setprop $RT $mode; GPU_PAGES=1441792; WARM=200; SAMP=60; SHOTS=" "; MOVE=; export GPU_PAGES WARM SAMP SHOTS MOVE
for p in base kakariko plain; do
  cp $R/totk-save-out/$p.sav $E/save-out-$p/save_0/slot_00/progress.sav
  ( sleep $((WARM + 2)); take $E $p 40 ) &
  sh $R/totkworld.sh gov $p $tag $C LARECOMP_SAVE_DIR=save-out-$p 2> /dev/null | grep -E 'fps_mean|WATCHDOG|exited'
  wait; grep -q totkrecomp $C/$p-focus.txt || { echo "$p: game not in front, stop"; exit 6; }
  [ "$(faults)" = 0 ] || { echo "fault in $p, stop"; exit 5; }; sleep 10
done
[ -n "$NOLOR" ] && exit 0
[ -d $dd ] || exit 3
echo "take() { setprop $PG write:\$1/pgo-load.profraw; sleep 4; mv \$1/pgo-load.profraw $C/load-\$2.profraw; setprop $PG reset; sleep \$3; setprop $PG write:\$1/pgo-run.profraw; sleep 4; mv \$1/pgo-run.profraw $C/\$2.profraw; setprop $PG ''; }; take $X/$L/files lor 40" > $R/pgohook.sh
LOR_HZ=0 LOR_SAMPLE_HOOK=$R/pgohook.sh sh lorbench.sh lor $tag 60 60 $FG=0 $RT=$mode 2>&1 | tail -1
