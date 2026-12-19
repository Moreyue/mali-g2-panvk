#!/system/bin/sh
# chain323 (exp234): is PANVK_G2_VT_TRACK=2 safe, and what is it worth in LOR (2.69 section 132).
# (1) under an 8-process load: vulkan_vtdep (default, track=2, and SKIP_PAIRS=6 which must fail), vulkan_unatt modes 0-8 x4
# with track=2; then the regression with track=2. (2) LOR, GPU bound as in chain288 (frame_rate=120, vsync=0, 979.2 MHz, top
# DDR step): n = default, t = track=2, three rounds each after a warm-up. (3) TOTK, four screenshots with track=2.
# settings.ini is restored and cmp-checked. usage: sh chain323.sh exp234
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c323; DL=/storage/emulated/0/Download
P=io.github.freefrank.lostodyssey; S=/data/data/$P/files/config/settings.ini; B=$R/lor-settings.ini.c323
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core
VT=debug.mesa.panvk.g2.vt.track; TT=$DL/panvk-totk; N=$R/drv/$1/libvulkan_panfrost.so; D=$DL/panvk-regress
cd $R; tag=${1:?tag}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN323_DONE; exit 3; fi
if pidof $P com.totkrecompandroid > /dev/null; then echo "game running, stop"; echo CHAIN323_DONE; exit 3; fi
[ -s $R/drv/$tag/libvulkan_panfrost.so ] || { echo "no driver"; echo CHAIN323_DONE; exit 2; }
grep -q '^frame_rate=60$' $S || { echo "settings.ini frame_rate is not 60, stop"; echo CHAIN323_DONE; exit 3; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN323_DONE; exit 3; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
grep -q '^vsync=1$' $S || { echo "settings.ini vsync is not 1, stop"; echo CHAIN323_DONE; exit 3; }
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
  echo CHAIN323_DONE
}
trap restore EXIT
trap 'exit 4' INT TERM HUP
f0=$(faults); echo "faults before $f0"
mkdir -p $C
echo "== 1 load test"
( export LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64
  for i in 1 2 3 4 5 6 7 8; do UNATT_BENCH=1 $R/bin/vulkan_unatt $N 1024 1024 100000000 0 > /dev/null 2>&1 & done )
sleep 2
vd() { # label rounds env
  l=$1; n=$2; shift 2; bad=0; k=0
  while [ $k -lt $n ]; do k=$((k+1))
    r=$(LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64 timeout 300 env "$@" $R/bin/vulkan_vtdep $N 6 20000 2>/dev/null)
    case "$r" in *"VTDEP_RESULT bad=0"*) ;; *) bad=$((bad+1)); echo "$r" | grep -v 'bad=0/' | head -4 ;; esac
  done
  echo "vtdep $l: fail $bad/$n faults $(faults)"
}
vd default 4 X=0; vd track2 12 PANVK_G2_VT_TRACK=2; vd skip6 1 PANVK_G2_BARRIER_SKIP_PAIRS=6
for m in 0 1 2 3 4 5 6 7 8; do
  bad=0; i=0; while [ $i -lt 4 ]; do i=$((i+1))
    r=$(LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64 PANVK_G2_VT_TRACK=2 timeout 120 $R/bin/vulkan_unatt $N 256 256 20 $m 2>/dev/null | grep -o -E 'bad_a=[0-9]+ bad_b=[0-9]+ bad_z=[0-9]+')
    [ "$r" = "bad_a=0 bad_b=0 bad_z=0" ] || { bad=$((bad+1)); echo "  m$m: $r"; }
  done
  echo "m$m: fail $bad/4"
done
for p in $(pidof vulkan_unatt); do kill -9 $p; done
sleep 1; echo "left $(pidof vulkan_unatt | wc -w) faults $(faults)"
[ "$(faults)" = "$f0" ] || { echo "fault in load test, stop"; exit 5; }
setprop $VT 2; sh regress.sh $tag > /dev/null 2>&1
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
  case $1 in n1|t1|t2) cp $DL/panvk-lor/$1-end.png $C/shot-$1.png 2>/dev/null ;; esac
  rm -f $DL/panvk-lor/$1-end.png $DL/panvk-lor/$1-map.png $DL/panvk-lor/$1-cnt.json
  echo "$1 faults $(faults) $(grep -E '^(frame_rate|vsync)=' $S | tr '\n' ' ')"
  [ "$(stat -c %Y /data/tombstones)" = "$n0" ] || { echo "new tombstone in $1, stop"; exit 6; }
  [ "$(faults)" = "$f0" ] || { echo "fault in $1, stop"; exit 5; }
}
g=1; cfg 0
lb nw $tag; lb tw $tag $VT=2
for k in 1 2 3; do lb n$k $tag; lb t$k $tag $VT=2; done
timeout 30 am force-stop $P; cat $B > $S
echo $hi > $G/max_freq; echo $lo > $G/min_freq; echo $thi > $T/max_freq; echo $tlo > $T/min_freq; echo 836000000 > $DD/min_freq
echo "== 3 TOTK screenshots"
for l in s1 s2 s3 s4; do
  if pidof $P > /dev/null; then echo "LOR running, stop"; exit 3; fi
  input keyevent KEYCODE_WAKEUP; cmd statusbar collapse
  sh totkab2.sh gov $l:$tag:$VT=2 2>&1 | grep -E "fps_mean|skipped" | cut -c1-110
  cp $TT/$l.png $C/totk-$l.png; rm -f $TT/$l.png $TT/$l-cnt?.json
  echo "$l faults $(faults)"; [ "$(faults)" = "$f0" ] || { echo "fault in $l, stop"; exit 5; }
done
