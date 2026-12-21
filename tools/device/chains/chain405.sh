#!/system/bin/sh
# chain405: exp289's options from the shared folder in TOTKDroid, Lookout Landing standing. Runs given as
# "<label> <hz|gov> <shots> <conf lines separated by ;>"; each run writes com.totkrecompandroid.conf in the shared
# folder as the G2 补帧 app does (a fifth word: another driver tag for that run) (the one there before comes back at the end), screenshots go to $C/shots for a look at
# the overlay. After each run: the driver's lines, SurfaceFlinger's frame rate for the game and the status file.
# LOCK=<label>:<hz> holds the GPU core clock for that run with the app's gpulock.sh (copy it next to this script).
# usage: sh chain405.sh <tag from exp289 on> [chain number for the output folder, default 405]
R=/data/local/tmp/mali-g2; N=${2:-405}; C=$R/sgtotk/c$N; S=/storage/emulated/0/panvk; F=$S/com.totkrecompandroid.conf
E=/storage/emulated/0/Android/data/com.totkrecompandroid/files
cd $R; tag=${1:?tag}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null || pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN${N}_DONE; exit 3; fi
[ -e $E/panvk.conf ] && { echo "panvk.conf in the game's folder, stop"; echo CHAIN${N}_DONE; exit 7; }
for p in framegen hud fps.limit refresh aniso lsfg.flow; do [ -z "$(getprop debug.mesa.panvk.g2.$p)" ] || { echo "debug.mesa.panvk.g2.$p is set, stop"; echo CHAIN${N}_DONE; exit 8; }; done
[ -e $S/all.conf ] && { echo "all.conf in $S, stop"; echo CHAIN${N}_DONE; exit 7; }
[ -s /data/local/tmp/g2fg-gpulock.state ] && { echo "a GPU clock lock from the app is on, stop"; echo CHAIN${N}_DONE; exit 9; }
T0=$(cut -d. -f1 /proc/uptime); mkdir -p $C/shots
[ -e $F ] && cp $F $C/conf-before
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() { timeout 30 am force-stop com.totkrecompandroid; [ -n "$LOCK" ] && sh $R/gpulock.sh stop > /dev/null 2>&1; dumpsys SurfaceFlinger --timestats -disable > /dev/null; rm -f $C/*.png
  if [ -e $C/conf-before ]; then cp $C/conf-before $F; else rm -f $F; fi
  echo "dmesg $(faults)"; echo CHAIN${N}_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
GPU_PAGES=1441792; WARM=110; SAMP=40; export GPU_PAGES WARM SAMP
run() { l=$1; hz=$2; rt=${5:-$tag}; shots=$(echo "$3" | tr , " "); [ "$shots" = - ] && shots=" "; echo "$4" | tr ";" "\n" > $F
  echo "== $l $hz $rt: $(tr '\n' ' ' < $F)"
  ( sleep $WARM; dumpsys SurfaceFlinger --timestats -enable -clear > /dev/null
    sleep $SAMP; dumpsys SurfaceFlinger --timestats -dump > $C/$l-sf.txt 2> /dev/null; dumpsys SurfaceFlinger --timestats -disable > /dev/null ) &
  cp $R/totk-save-out/base.sav $E/save-out-base/save_0/slot_00/progress.sav
  t=$(date '+%m-%d %H:%M:%S.000')
  # REC=<label>:<second>: 3 s of screen recording at half size from that second, for the overlay on every frame.
  case "$REC" in $l:*) ( sleep ${REC#*:}; screenrecord --size 1704x1136 --bit-rate 20000000 --time-limit 3 $C/shots/$l.mp4 ) & ;; esac
  # LOCK=<label>:<hz>: the app's GPU clock lock (gpulock.sh next to this script, as root) for that run, started before the game.
  case "$LOCK" in $l:*) sh $R/gpulock.sh start com.totkrecompandroid ${LOCK#*:} > $C/$l-lock.txt 2>&1 & ;; esac
  SHOTS="$shots" sh $R/totkworld.sh $hz $l $rt $C LARECOMP_SAVE_DIR=save-out-base 2> /dev/null | grep -E 'fps_mean|clk|WATCHDOG'
  wait
  case "$LOCK" in $l:*) echo "$l after the game: lock $(sh $R/gpulock.sh status | cut -d'|' -f1,4,5), state file $([ -e /data/local/tmp/g2fg-gpulock.state ] && echo left || echo gone)" ;; esac
  for s in $shots; do [ -e $C/$l-$s.png ] && mv $C/$l-$s.png $C/shots/; done
  logcat -d -T "$t" 2> /dev/null | grep -E 'panvk(:| framegen| lsfg| hud)' | sed 's/^.*MESA *: //' > $C/$l-fg.txt
  grep -E ' from /|left alone|hud|overlay|anisotropic|asked for|LSFG|swapchain [0-9]' $C/$l-fg.txt | sort | uniq -c | sort -rn | head -10
  grep 'GPU' $C/$l-fg.txt | tail -2; grep 'frames/s' $C/$l-fg.txt | tail -2
  awk '/^layerName/ {k=/totkrecomp/} k && /^(totalFrames|droppedFrames|averageFPS)/' $C/$l-sf.txt | tr '\n' ' '; echo
  echo "$l present to present: $(awk '/^layerName/ {k=/totkrecomp/} k && /^present2present histogram/ {getline; print; exit}' $C/$l-sf.txt | tr ' ' '\n' | grep -v '=0$' | tr '\n' ' ')"
  grep -q totkrecomp $C/$l-focus.txt || echo "$l: game not in front"
  cp $S/com.totkrecompandroid.status $C/$l-status.txt 2> /dev/null && sed "s/^/$l status: /" $C/$l-status.txt
  sleep 20; }
if [ -n "$RUNS" ]; then
  echo "$RUNS" | tr '|' '\n' | while read l hz shots conf rt; do run $l $hz "$(echo $shots | tr ',' ' ')" "$conf" $rt; done
else
  run a 979200000 - "PANVK_G2_FRAMEGEN=5;PANVK_G2_LSFG_FLOW=25"
  run b 979200000 100,102,104,106,108 "PANVK_G2_FRAMEGEN=5;PANVK_G2_LSFG_FLOW=25;PANVK_G2_HUD=2;PANVK_G2_HUD_POS=1"
fi
