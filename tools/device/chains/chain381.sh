#!/system/bin/sh
# chain381: LOR, old driver against new, 979.2 MHz, DDR at its top step, with screenshots and counters (chain379's LOR
# part was lost to the lock screen and to LOR's update prompt; the update check is off here for the runs).
# usage: sh chain381.sh <old tag> <new tag>
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c381; DL=/storage/emulated/0/Download
P=io.github.freefrank.lostodyssey; S=/data/data/$P/files/config/settings.ini; B=$R/lor-settings.ini.c381
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core
VT=debug.mesa.panvk.g2.vt.track; FG=debug.mesa.panvk.g2.framegen; TT=$DL/panvk-totk; N=$R/drv/$2/libvulkan_panfrost.so; D=$DL/panvk-regress
cd $R; old=${1:?old}; tag=${2:?new}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN381_DONE; exit 3; fi
if pidof $P com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "game running, stop"; echo CHAIN381_DONE; exit 3; fi
[ -s $R/drv/$tag/libvulkan_panfrost.so ] || { echo "no driver"; echo CHAIN381_DONE; exit 2; }
grep -q '^frame_rate=60$' $S || { echo "settings.ini frame_rate is not 60, stop"; echo CHAIN381_DONE; exit 3; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN381_DONE; exit 3; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
grep -q '^vsync=1$' $S || { echo "settings.ini vsync is not 1, stop"; echo CHAIN381_DONE; exit 3; }
T=/sys/class/devfreq/gpufreq_top; tlo=$(cat $T/min_freq); thi=$(cat $T/max_freq)
cp -p $S $B
E=/storage/emulated/0/Android/data/com.totkrecompandroid/files
restore() {
  for p in $(pidof vulkan_unatt vulkan_vtdep vulkan_order vulkan_tiles); do kill -9 $p; done
  setprop $VT ""; setprop $FG ""; timeout 30 am force-stop com.totkrecompandroid
  timeout 30 am force-stop $P; rm -rf $E/save-bench $E/bench.ini
  cat $B > $S
  cmp -s $S $B && echo "settings.ini restored $(stat -c '%u %g %a' $S) $(grep '^frame_rate' $S)" || echo "SETTINGS RESTORE FAILED"
  cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || cat $R/lor-orig.so > $dd/libvulkan_panfrost.so
  cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so && echo "lib restored $(stat -c '%u %g %a' $dd/libvulkan_panfrost.so)" || echo "LIB RESTORE FAILED"
  echo $hi > $G/max_freq; echo $lo > $G/min_freq
  echo $thi > $T/max_freq; echo $tlo > $T/min_freq
  echo 9600000000 > $DD/max_freq; echo 836000000 > $DD/min_freq
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"
  echo "dmesg $(faults)"
  echo CHAIN381_DONE
}
trap restore EXIT
trap 'exit 4' INT TERM HUP
f0=$(faults); echo "faults before $f0"
mkdir -p $C
echo "== 2 LOR"
cfg() { # vsync
  timeout 30 am force-stop $P
  sed "s/^frame_rate=60\$/frame_rate=120/; s/^vsync=1\$/vsync=$1/; s/^automatic_updates=1\$/automatic_updates=0/" $B > $R/lor-settings.ini.new; cat $R/lor-settings.ini.new > $S; rm -f $R/lor-settings.ini.new
  echo "settings $(grep -E '^(frame_rate|vsync|automatic_updates)=' $S | tr '\n' ' ')"
}
lb() { # label tag [prop=value ...]
  if pidof com.totkrecompandroid > /dev/null; then echo "TOTK running, stop"; exit 3; fi
  cfg 0 > /dev/null # the game may rewrite the file
  n0=$(stat -c %Y /data/tombstones)
  if [ $g = 1 ]; then LOR_DDR=1 LOR_TOP_HZ=979200000 LOR_CNT=1 sh lorbench.sh $1 $2 60 30 $3 $4 2>&1 | tail -1
  else LOR_HZ=0 LOR_CNT=1 sh lorbench.sh $1 $2 60 30 2>&1 | tail -1; fi
  cp $DL/panvk-lor/$1-cnt.json $C/ 2>/dev/null
  case $1 in n1|o1) cp $DL/panvk-lor/$1-end.png $C/shot-$1.png 2>/dev/null ;; esac
  rm -f $DL/panvk-lor/$1-end.png $DL/panvk-lor/$1-map.png $DL/panvk-lor/$1-cnt.json
  echo "$1 faults $(faults) $(grep -E '^(frame_rate|vsync|automatic_updates)=' $S | tr '\n' ' ')"
  [ "$(stat -c %Y /data/tombstones)" = "$n0" ] || { echo "new tombstone in $1, stop"; exit 6; }
  [ "$(faults)" = "$f0" ] || { echo "fault in $1, stop"; exit 5; }
}
g=1; cfg 0
sh unlocked.sh || exit 3
lb nw $tag; lb ow $old
for k in 1 2 3; do lb o$k $old; lb n$k $tag; done
timeout 30 am force-stop $P; cat $B > $S
