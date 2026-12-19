#!/system/bin/sh
# chain350 (exp249): why a present takes 22 ms on LOR with frame generation (chain348's g3: 30.5 + 30.5 frames a second).
# Stacks of the presenting thread while it runs. usage: sh chain350.sh exp249
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c350; DL=/storage/emulated/0/Download
P=io.github.freefrank.lostodyssey; S=/data/data/$P/files/config/settings.ini; B=$R/lor-settings.ini.c350
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core
VT=debug.mesa.panvk.g2.vt.track; FG=debug.mesa.panvk.g2.framegen; TT=$DL/panvk-totk; N=$R/drv/$1/libvulkan_panfrost.so; D=$DL/panvk-regress
cd $R; tag=${1:?tag}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN350_DONE; exit 3; fi
if pidof $P com.totkrecompandroid > /dev/null; then echo "game running, stop"; echo CHAIN350_DONE; exit 3; fi
[ -s $R/drv/$tag/libvulkan_panfrost.so ] || { echo "no driver"; echo CHAIN350_DONE; exit 2; }
grep -q '^frame_rate=60$' $S || { echo "settings.ini frame_rate is not 60, stop"; echo CHAIN350_DONE; exit 3; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN350_DONE; exit 3; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
grep -q '^vsync=1$' $S || { echo "settings.ini vsync is not 1, stop"; echo CHAIN350_DONE; exit 3; }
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
  echo CHAIN350_DONE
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
stacks() { # label: user stacks of the presenting thread, the distinct ones counted
  sleep 70; q=$(pidof $P); t=$(logcat -d -v threadtime -t 4000 | grep 'panvk framegen: .*frames/s' | tail -1 | awk '{print $4}')
  [ -n "$q" ] && [ -n "$t" ] || { echo "no thread"; return; }
  echo "pid $q thread $t $(cat /proc/$q/task/$t/comm)"; : > $C/$1-stacks.txt
  for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
    debuggerd -b $q 2>&1 | awk -v t=$t '/sysTid=/ {k=index($0,"sysTid=" t)} k && /#[01][0-9]/' | head -14 | sed 's/(BuildId.*//; s/^ *//' > $C/st.tmp
    { echo "@@ $i"; cat $C/st.tmp; } >> $C/$1-stacks.txt
  done
  grep -A7 '^@@' $C/$1-stacks.txt | grep -E '#0[2-6]' | sed 's/^#0[0-9] pc [0-9a-f]* *//' | sort | uniq -c | sort -rn | head -14; }
for k in 3; do
  [ $k = 3 ] && setprop $FG 3
  t=$(date '+%m-%d %H:%M:%S.000'); shown g$k; stacks g$k & lb g$k $tag; wait; setprop $FG ""
  logcat -d -T "$t" 2> /dev/null | grep 'panvk framegen' | sed 's/^.*panvk framegen/framegen/' > $C/g$k-fg.txt
  echo "g$k $(cat $C/g$k-hz.txt) $(awk '/^layerName/ {k=/lostodyssey/} k && /^(layerName|totalFrames|averageFPS)/' $C/g$k-sf.txt | tr '\n' ' ')"
  awk '/^layerName/ {k=/lostodyssey/} /^presentToPresent histogram/ {h=k; next} h {print; h=0}' $C/g$k-sf.txt | tr ' ' '\n' | grep -v '=0$' | tr '\n' ' '; echo
  head -4 $C/g$k-fg.txt; tail -4 $C/g$k-fg.txt
done
timeout 30 am force-stop $P; cat $B > $S
