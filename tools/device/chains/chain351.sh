#!/system/bin/sh
# chain351: LOR with frame generation and the guard against the system's own frame limit (exp250): g0 off, g3 on, twice.
# With the limit on (60 in /data/system/mcd/df) g3 has to fall back to the game's own rate in a third of a second.
# usage: sh chain351.sh exp250
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c351; DL=/storage/emulated/0/Download
P=io.github.freefrank.lostodyssey; S=/data/data/$P/files/config/settings.ini; B=$R/lor-settings.ini.c351
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core
VT=debug.mesa.panvk.g2.vt.track; FG=debug.mesa.panvk.g2.framegen; TT=$DL/panvk-totk; N=$R/drv/$1/libvulkan_panfrost.so; D=$DL/panvk-regress
cd $R; tag=${1:?tag}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN351_DONE; exit 3; fi
if pidof $P com.totkrecompandroid > /dev/null; then echo "game running, stop"; echo CHAIN351_DONE; exit 3; fi
[ -s $R/drv/$tag/libvulkan_panfrost.so ] || { echo "no driver"; echo CHAIN351_DONE; exit 2; }
grep -q '^frame_rate=60$' $S || { echo "settings.ini frame_rate is not 60, stop"; echo CHAIN351_DONE; exit 3; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN351_DONE; exit 3; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
grep -q '^vsync=1$' $S || { echo "settings.ini vsync is not 1, stop"; echo CHAIN351_DONE; exit 3; }
T=/sys/class/devfreq/gpufreq_top; tlo=$(cat $T/min_freq); thi=$(cat $T/max_freq)
cp -p $S $B
restore() {
  for p in $(pidof vulkan_unatt vulkan_vtdep); do kill -9 $p; done
  setprop $VT ""; setprop $FG ""; timeout 30 am force-stop com.totkrecompandroid
  timeout 30 am force-stop $P
  cat $B > $S
  cmp -s $S $B && echo "settings.ini restored $(stat -c '%u %g %a' $S) $(grep '^frame_rate' $S)" || echo "SETTINGS RESTORE FAILED"
  cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || cat $R/lor-orig.so > $dd/libvulkan_panfrost.so
  cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so && echo "lib restored $(stat -c '%u %g %a' $dd/libvulkan_panfrost.so)" || echo "LIB RESTORE FAILED"
  echo $hi > $G/max_freq; echo $lo > $G/min_freq
  echo $thi > $T/max_freq; echo $tlo > $T/min_freq
  echo 9600000000 > $DD/max_freq; echo 836000000 > $DD/min_freq
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"
  echo "dmesg $(faults)"
  echo CHAIN351_DONE
}
trap restore EXIT
trap 'exit 4' INT TERM HUP
f0=$(faults); echo "faults before $f0"
mkdir -p $C
lb() { # label tag [prop=value ...]
  if pidof com.totkrecompandroid > /dev/null; then echo "TOTK running, stop"; exit 3; fi
  cfg 0 > /dev/null # the game may rewrite the file
  n0=$(stat -c %Y /data/tombstones)
  if [ $g = 1 ]; then LOR_DDR=1 LOR_TOP_HZ=979200000 LOR_CNT=1 sh lorbench.sh $1 $2 60 30 $3 $4 2>&1 | tail -1
  else LOR_HZ=0 LOR_CNT=1 sh lorbench.sh $1 $2 60 30 2>&1 | tail -1; fi
  cp $DL/panvk-lor/$1-cnt.json $C/ 2>/dev/null
  case $1 in n1|o1) cp $DL/panvk-lor/$1-end.png $C/shot-$1.png 2>/dev/null ;; esac
  rm -f $DL/panvk-lor/$1-end.png $DL/panvk-lor/$1-map.png $DL/panvk-lor/$1-cnt.json
  echo "$1 faults $(faults) $(grep -E '^(frame_rate|vsync)=' $S | tr '\n' ' ')"
  [ "$(stat -c %Y /data/tombstones)" = "$n0" ] || { echo "new tombstone in $1, stop"; exit 6; }
  [ "$(faults)" = "$f0" ] || { echo "fault in $1, stop"; exit 5; }
}
echo "== 3 frame generation on LOR, governor, the user's settings"
cfg() { timeout 30 am force-stop $P; cat $B > $S; }
shown() { ( sleep 62; dumpsys SurfaceFlinger --timestats -enable -clear > /dev/null; dumpsys SurfaceFlinger | grep -m1 -o 'vsyncRate=[0-9.]* Hz' > $C/$1-hz.txt
    sleep 24; dumpsys SurfaceFlinger --timestats -dump > $C/$1-sf.txt 2> /dev/null; dumpsys SurfaceFlinger --timestats -disable > /dev/null ) & }
g=0
for k in 0 3 0b 3b; do
  case $k in 3*) setprop $FG 3 ;; esac
  t=$(date '+%m-%d %H:%M:%S.000'); shown g$k; lb g$k $tag; wait; setprop $FG ""
  logcat -d -T "$t" 2> /dev/null | grep 'panvk framegen' | sed 's/^.*panvk framegen/framegen/' > $C/g$k-fg.txt
  echo "g$k $(cat $C/g$k-hz.txt) $(awk '/^layerName/ {k=/lostodyssey/} k && /^(layerName|totalFrames|averageFPS)/' $C/g$k-sf.txt | tr '\n' ' ')"
  awk '/^layerName/ {k=/lostodyssey/} /^presentToPresent histogram/ {h=k; next} h {print; h=0}' $C/g$k-sf.txt | tr ' ' '\n' | grep -v '=0$' | tr '\n' ' '; echo
  grep -E 'frames/s|holds' $C/g$k-fg.txt
  logcat -d -T "$t" 2> /dev/null | grep -o 'DynamicFPS DF top: .*lostodyssey.*' | uniq -c | tail -12
done
timeout 30 am force-stop $P; cat $B > $S
