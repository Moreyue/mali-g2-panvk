#!/system/bin/sh
# chain287 (exp209 defaults vs vendor, LOR at frame_rate=120). LOR has been capped at 60 fps at 979.2 MHz,
# so its A/B only showed per-frame counters; with settings.ini frame_rate=120 it can run GPU-bound.
# settings.ini is backed up, only frame_rate is changed, and it is restored and cmp-checked at the end.
# Rounds (LOR_DDR=1, LOR_CNT=1, 979.2 MHz): wn / wv warm, then n / v x3 alternating, screenshot of n1 / v1 kept.
# usage: sh chain287.sh exp209
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c287; DL=/storage/emulated/0/Download
P=io.github.freefrank.lostodyssey; S=/data/data/$P/files/config/settings.ini; B=$R/lor-settings.ini.c287
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core
cd $R; tag=${1:?tag}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN287_DONE; exit 3; fi
if pidof $P com.totkrecompandroid > /dev/null; then echo "game running, stop"; echo CHAIN287_DONE; exit 3; fi
[ -s $R/drv/$tag/libvulkan_panfrost.so ] || { echo "no driver"; echo CHAIN287_DONE; exit 2; }
grep -q '^frame_rate=60$' $S || { echo "settings.ini frame_rate is not 60, stop"; echo CHAIN287_DONE; exit 3; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN287_DONE; exit 3; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
cp -p $S $B
restore() {
  timeout 30 am force-stop $P
  cat $B > $S
  cmp -s $S $B && echo "settings.ini restored $(stat -c '%u %g %a' $S) $(grep '^frame_rate' $S)" || echo "SETTINGS RESTORE FAILED"
  cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || cat $R/lor-orig.so > $dd/libvulkan_panfrost.so
  cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so && echo "lib restored $(stat -c '%u %g %a' $dd/libvulkan_panfrost.so)" || echo "LIB RESTORE FAILED"
  echo $hi > $G/max_freq; echo $lo > $G/min_freq
  echo 9600000000 > $DD/max_freq; echo 836000000 > $DD/min_freq
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"
  echo "dmesg $(faults)"
  echo CHAIN287_DONE
}
trap restore EXIT
trap 'exit 4' INT TERM HUP
f0=$(faults); echo "faults before $f0"
mkdir -p $C
sed 's/^frame_rate=60$/frame_rate=120/' $B > $R/lor-settings.ini.new; cat $R/lor-settings.ini.new > $S; rm -f $R/lor-settings.ini.new
echo "settings $(grep '^frame_rate' $S) $(stat -c '%u %g %a' $S)"
lb() { # label tag
  LOR_DDR=1 LOR_CNT=1 sh lorbench.sh $1 $2 60 30 2>&1 | tail -1
  cp $DL/panvk-lor/$1-cnt.json $C/ 2>/dev/null
  case $1 in n1|v1) cp $DL/panvk-lor/$1-end.png $C/shot-$1.png 2>/dev/null ;; esac
  rm -f $DL/panvk-lor/$1-end.png $DL/panvk-lor/$1-cnt.json
  echo "$1 faults $(faults)"
  [ "$(faults)" = "$f0" ] || { echo "fault in $1, stop"; exit 5; }
  if pidof com.totkrecompandroid > /dev/null; then echo "TOTK running, stop"; exit 3; fi
}
lb wn $tag; lb wv vendor
for k in 1 2 3; do lb n$k $tag; lb v$k vendor; done
