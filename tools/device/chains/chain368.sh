#!/system/bin/sh
# chain368 (exp252, PANVK_G2_IMPORT_CLEAN): nothing got worse. hostimport, vtdep, 36 regression cases, then LOR at
# 979.2 MHz, frame_rate=120 vsync=0: o = exp250, n = exp252, two rounds. LOR imports no host memory, so the new code
# returns at once there. hostimport also reads uniform buffers the CPU wrote without cleaning (UBO lines): exp250 and
# clean=0 get old rows, the default must get none.
# usage: sh chain368.sh exp252
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c368; DL=/storage/emulated/0/Download
P=io.github.freefrank.lostodyssey; S=/data/data/$P/files/config/settings.ini; B=$R/lor-settings.ini.c368
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core
VT=debug.mesa.panvk.g2.vt.track; FG=debug.mesa.panvk.g2.framegen; TT=$DL/panvk-totk; N=$R/drv/$1/libvulkan_panfrost.so; D=$DL/panvk-regress
cd $R; tag=${1:?tag}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN368_DONE; exit 3; fi
if pidof $P com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "game running, stop"; echo CHAIN368_DONE; exit 3; fi
[ -s $R/drv/$tag/libvulkan_panfrost.so ] || { echo "no driver"; echo CHAIN368_DONE; exit 2; }
grep -q '^frame_rate=60$' $S || { echo "settings.ini frame_rate is not 60, stop"; echo CHAIN368_DONE; exit 3; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN368_DONE; exit 3; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
grep -q '^vsync=1$' $S || { echo "settings.ini vsync is not 1, stop"; echo CHAIN368_DONE; exit 3; }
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
  echo CHAIN368_DONE
}
trap restore EXIT
trap 'exit 4' INT TERM HUP
f0=$(faults); echo "faults before $f0"
mkdir -p $C
LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64; N=$R/drv/$tag/libvulkan_panfrost.so
hi() { # driver tag, value of PANVK_G2_IMPORT_CLEAN or empty
  echo "hostimport $1 clean=${2:-default}: $(LD_LIBRARY_PATH=$LV PANVK_G2_HOST_IMPORT=3 env ${2:+PANVK_G2_IMPORT_CLEAN=$2} timeout 200 $R/bin/vulkan_hostimport $R/drv/$1/libvulkan_panfrost.so 16 4 2>/dev/null | grep -E 'DIRTY|RACE|UBO|RESULT' | tr '\n' ';') faults $(faults)"; }
hi exp250; hi $tag 0; hi $tag 1; hi $tag 2; hi $tag; hi $tag
echo "vtdep: $(LD_LIBRARY_PATH=$LV timeout 100 $R/bin/vulkan_vtdep $N 6 20000 2>/dev/null | grep RESULT)"
[ "$(faults)" = "$f0" ] || { echo "fault, stop"; exit 5; }
sh regress.sh $tag > /dev/null 2>&1
setprop $VT ""; p=$(grep -c PASS $D/$tag.txt); x=$(grep -c FAIL $D/$tag.txt); echo "regress pass=$p fail=$x faults=$(faults)"
[ "$x" = 0 ] && [ "$p" -ge 36 ] && [ "$(faults)" = "$f0" ] || { echo "regression failed, stop"; exit 5; }
echo "== 2 LOR"
cfg() { # vsync
  timeout 30 am force-stop $P
  sed "s/^frame_rate=60\$/frame_rate=120/; s/^vsync=1\$/vsync=$1/" $B > $R/lor-settings.ini.new; cat $R/lor-settings.ini.new > $S; rm -f $R/lor-settings.ini.new
  echo "settings $(grep -E '^(frame_rate|vsync)=' $S | tr '\n' ' ')"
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
  echo "$1 faults $(faults) $(grep -E '^(frame_rate|vsync)=' $S | tr '\n' ' ')"
  [ "$(stat -c %Y /data/tombstones)" = "$n0" ] || { echo "new tombstone in $1, stop"; exit 6; }
  [ "$(faults)" = "$f0" ] || { echo "fault in $1, stop"; exit 5; }
}
g=1; cfg 0
lb nw $tag; lb ow exp250
for k in 1 2; do lb o$k exp250; lb n$k $tag; done
timeout 30 am force-stop $P; cat $B > $S
