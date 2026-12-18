#!/system/bin/sh
# chain308 (exp221 defaults). (1) LOR against the vendor driver, GPU cycles per frame (979.2 MHz, top DDR step,
# frame_rate=120, vsync=0), ABBA after one warm-up round each. (2) TOTK, system governor: one round that compiles
# everything again (PAN_G2_LINK_VARY=6: bit 2 does nothing but change the cache key) and writes map.txt (module to
# binary), then one round with PANVK_G2_VS_PROFILE for the vertex weights of the shaders exp221 makes (2.69 section 128).
# usage: sh chain308.sh exp221
VPR=debug.mesa.panvk.g2.vs.profile; DB=debug.mesa.panvk.g2.dump.bin; DS=debug.mesa.panvk.g2.dump.spv
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c308; DL=/storage/emulated/0/Download
P=io.github.freefrank.lostodyssey; S=/data/data/$P/files/config/settings.ini; B=$R/lor-settings.ini.c308
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core
LV=debug.mesa.pan.g2.link.vary; EA=debug.mesa.panvk.g2.early.vs; N=$R/drv/$1/libvulkan_panfrost.so; D=$DL/panvk-regress
cd $R; tag=${1:?tag}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN308_DONE; exit 3; fi
if pidof $P com.totkrecompandroid > /dev/null; then echo "game running, stop"; echo CHAIN308_DONE; exit 3; fi
[ -s $R/drv/$tag/libvulkan_panfrost.so ] || { echo "no driver"; echo CHAIN308_DONE; exit 2; }
grep -q '^frame_rate=60$' $S || { echo "settings.ini frame_rate is not 60, stop"; echo CHAIN308_DONE; exit 3; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN308_DONE; exit 3; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
grep -q '^vsync=1$' $S || { echo "settings.ini vsync is not 1, stop"; echo CHAIN308_DONE; exit 3; }
T=/sys/class/devfreq/gpufreq_top; tlo=$(cat $T/min_freq); thi=$(cat $T/max_freq)
cp -p $S $B
restore() {
  for p in $(pidof vulkan_unatt); do kill -9 $p; done
  setprop $LV ""; setprop $EA ""; setprop $VPR ""; setprop $DB ""; setprop $DS ""
  timeout 30 am force-stop com.totkrecompandroid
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
  echo CHAIN308_DONE
}
trap restore EXIT
trap 'exit 4' INT TERM HUP
f0=$(faults); echo "faults before $f0"
mkdir -p $C
echo "== 1 LOR"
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
  case $1 in n1|v1) cp $DL/panvk-lor/$1-end.png $C/shot-$1.png 2>/dev/null ;; esac
  rm -f $DL/panvk-lor/$1-end.png $DL/panvk-lor/$1-map.png $DL/panvk-lor/$1-cnt.json
  echo "$1 faults $(faults) $(grep -E '^(frame_rate|vsync)=' $S | tr '\n' ' ')"
  [ "$(stat -c %Y /data/tombstones)" = "$n0" ] || { echo "new tombstone in $1, stop"; exit 6; }
  [ "$(faults)" = "$f0" ] || { echo "fault in $1, stop"; exit 5; }
}
g=1; cfg 0
lb nw $tag; lb vw vendor
lb n1 $tag; lb v1 vendor; lb v2 vendor; lb n2 $tag; lb n3 $tag; lb v3 vendor
timeout 30 am force-stop $P; cat $B > $S
echo $hi > $G/max_freq; echo $lo > $G/min_freq; echo $thi > $T/max_freq; echo $tlo > $T/min_freq; echo 836000000 > $DD/min_freq
echo "== 2 TOTK profile"
TT=$DL/panvk-totk
rm -rf $DL/panvk-fsprof $DL/panvk-bin $DL/panvk-spv; mkdir -p $DL/panvk-fsprof $DL/panvk-bin $DL/panvk-spv; chmod 777 $DL/panvk-fsprof $DL/panvk-bin $DL/panvk-spv
for s in pc:$DS=1:$DB=1 pw:$VPR=5:$DB=1; do
  l=${s%%:*}; if pidof $P > /dev/null; then echo "LOR running, stop"; exit 3; fi
  input keyevent KEYCODE_WAKEUP; cmd statusbar collapse
  sh totkab2.sh gov $l:$tag:$LV=6:${s#*:} 2>&1 | grep -E "fps_mean|skipped" | cut -c1-110
  rm -f $TT/$l.png $TT/$l-cnt?.json
  echo "$l faults $(faults)"; [ "$(faults)" = "$f0" ] || { echo "fault in $l, stop"; exit 5; }
done
mkdir -p $C/prof; cp -r $DL/panvk-fsprof $DL/panvk-bin $C/prof/; cp $DL/panvk-spv/map.txt $C/prof/
echo "prof $(ls $C/prof/panvk-fsprof | wc -l) bins $(ls $C/prof/panvk-bin | wc -l) map $(wc -l < $C/prof/map.txt) spv $(ls $DL/panvk-spv | wc -l)"
rm -rf $DL/panvk-fsprof $DL/panvk-bin
