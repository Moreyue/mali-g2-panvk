#!/system/bin/sh
# chain326 (exp237, 2.69 section 132): what the waits at the start and end of command buffers are worth with PANVK_G2_VT_TRACK=2.
# TOTK at 238.74 MHz, DDR 2750: b = default, s = 6 (no wait for earlier command buffers), e = 10 (none at the end), x = 14 (neither).
# Bits 2 and 3 lose dependencies: measurement only. Three rounds each. usage: sh chain326.sh exp237
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c326; DL=/storage/emulated/0/Download
P=io.github.freefrank.lostodyssey; S=/data/data/$P/files/config/settings.ini; B=$R/lor-settings.ini.c326
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core
VT=debug.mesa.panvk.g2.vt.track; TT=$DL/panvk-totk; N=$R/drv/$1/libvulkan_panfrost.so; D=$DL/panvk-regress
cd $R; tag=${1:?tag}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN326_DONE; exit 3; fi
if pidof $P com.totkrecompandroid > /dev/null; then echo "game running, stop"; echo CHAIN326_DONE; exit 3; fi
[ -s $R/drv/$tag/libvulkan_panfrost.so ] || { echo "no driver"; echo CHAIN326_DONE; exit 2; }
grep -q '^frame_rate=60$' $S || { echo "settings.ini frame_rate is not 60, stop"; echo CHAIN326_DONE; exit 3; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN326_DONE; exit 3; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
grep -q '^vsync=1$' $S || { echo "settings.ini vsync is not 1, stop"; echo CHAIN326_DONE; exit 3; }
T=/sys/class/devfreq/gpufreq_top; tlo=$(cat $T/min_freq); thi=$(cat $T/max_freq)
cp -p $S $B
restore() {
  for p in $(pidof vulkan_unatt vulkan_vtdep); do kill -9 $p; done
  setprop $VT ""; timeout 30 am force-stop com.totkrecompandroid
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
  echo CHAIN326_DONE
}
trap restore EXIT
trap 'exit 4' INT TERM HUP
f0=$(faults); echo "faults before $f0"
mkdir -p $C
echo $hi > $G/max_freq; echo $lo > $G/min_freq; echo $thi > $T/max_freq; echo $tlo > $T/min_freq; echo 836000000 > $DD/min_freq
echo "== 3 TOTK"
pgrep -f lorbench > /dev/null && echo "lorbench still there"
tk() { # label spec
  if pidof $P > /dev/null; then echo "LOR running, stop"; exit 3; fi
  input keyevent KEYCODE_WAKEUP; cmd statusbar collapse
  sh $R/pinfreq.sh 2750000000 112 0 $DD > /dev/null 2>&1 &
  sh totkab2.sh 238740000 $1:$tag$2 2>&1 | grep -E "fps_mean|skipped" | cut -c1-110
  for i in 1 2 3 4 5; do cp $TT/$1-cnt$i.json $C/ 2>/dev/null; rm -f $TT/$1-cnt$i.json; done
  [ -n "$2" ] && cp $TT/$1.png $C/totk-$1.png; rm -f $TT/$1.png
  wait
  echo "$1 faults $(faults)"; [ "$(faults)" = "$f0" ] || { echo "fault in $1, stop"; exit 5; }
}
tk w0; tk wx :$VT=14
for k in 1 2 3; do tk b$k; tk s$k :$VT=6; tk e$k :$VT=10; tk x$k :$VT=14; done
