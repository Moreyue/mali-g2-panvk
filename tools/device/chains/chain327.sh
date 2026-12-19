#!/system/bin/sh
# chain327 (exp238, 2.69 section 132): chain326 again. There the first compute work of every command buffer still counted as
# unknown, so bit 2 did not price the waits for the compute subqueue. b = default, s = 6, x = 14, three rounds each at 238.74 MHz,
# then one diagnostic round of x and of b. Bits 2 and 3 lose dependencies: measurement only. usage: sh chain327.sh exp238
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c327; DL=/storage/emulated/0/Download
P=io.github.freefrank.lostodyssey; S=/data/data/$P/files/config/settings.ini; B=$R/lor-settings.ini.c327
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core
VT=debug.mesa.panvk.g2.vt.track; DG=debug.mesa.panvk.g2.diagnostics; TA=debug.mesa.panvk.g2.trace.after.s; EV=$DL/panvk-g2-driver-events.log; TT=$DL/panvk-totk; N=$R/drv/$1/libvulkan_panfrost.so; D=$DL/panvk-regress
cd $R; tag=${1:?tag}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN327_DONE; exit 3; fi
if pidof $P com.totkrecompandroid > /dev/null; then echo "game running, stop"; echo CHAIN327_DONE; exit 3; fi
[ -s $R/drv/$tag/libvulkan_panfrost.so ] || { echo "no driver"; echo CHAIN327_DONE; exit 2; }
grep -q '^frame_rate=60$' $S || { echo "settings.ini frame_rate is not 60, stop"; echo CHAIN327_DONE; exit 3; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN327_DONE; exit 3; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
grep -q '^vsync=1$' $S || { echo "settings.ini vsync is not 1, stop"; echo CHAIN327_DONE; exit 3; }
T=/sys/class/devfreq/gpufreq_top; tlo=$(cat $T/min_freq); thi=$(cat $T/max_freq)
cp -p $S $B
restore() {
  for p in $(pidof vulkan_unatt vulkan_vtdep); do kill -9 $p; done
  setprop $VT ""; setprop $DG ""; setprop $TA ""; rm -f $EV; timeout 30 am force-stop com.totkrecompandroid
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
  echo CHAIN327_DONE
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
for k in 1 2 3; do tk b$k; tk s$k :$VT=6; tk x$k :$VT=14; done
for v in 2 14; do
  : > $EV; chmod 666 $EV
  tk dg$v :$VT=$v:$DG=1:$TA=9999
  grep -a -E "recstat|sbwstat" $EV | grep -a -v -E "memsync|memmap" | sed 's/^PANVK_G2_V1 pid=[0-9]* tid=[0-9]* //' | tail -10 | cut -c1-760 > $C/dg$v-diag.txt
  echo "track=$v"; tail -5 $C/dg$v-diag.txt; rm -f $EV
done
