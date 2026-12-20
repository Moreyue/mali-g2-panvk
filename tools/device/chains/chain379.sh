#!/system/bin/sh
# chain379: acceptance of exp259 (dFdx/dFdy, stack slots of spilled values, CLPER quad operations), and what holds
# Lookout Landing at 41 fps. Synthetic tests, regression, LOR at 979.2 MHz (o = old, n = new, with screenshots), TOTK
# turning in the cave without the frame cap, then Lookout Landing on the new driver: as it is, with the render thread
# forced onto the two fastest cores (a faster CPU), with GPU and DDR at their top clocks (a faster GPU), and both.
# usage: sh chain379.sh <old tag> <new tag>
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c379; DL=/storage/emulated/0/Download
P=io.github.freefrank.lostodyssey; S=/data/data/$P/files/config/settings.ini; B=$R/lor-settings.ini.c379
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core
VT=debug.mesa.panvk.g2.vt.track; FG=debug.mesa.panvk.g2.framegen; TT=$DL/panvk-totk; N=$R/drv/$2/libvulkan_panfrost.so; D=$DL/panvk-regress
cd $R; old=${1:?old}; tag=${2:?new}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN379_DONE; exit 3; fi
if pidof $P com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "game running, stop"; echo CHAIN379_DONE; exit 3; fi
[ -s $R/drv/$tag/libvulkan_panfrost.so ] || { echo "no driver"; echo CHAIN379_DONE; exit 2; }
grep -q '^frame_rate=60$' $S || { echo "settings.ini frame_rate is not 60, stop"; echo CHAIN379_DONE; exit 3; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN379_DONE; exit 3; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
grep -q '^vsync=1$' $S || { echo "settings.ini vsync is not 1, stop"; echo CHAIN379_DONE; exit 3; }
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
  echo CHAIN379_DONE
}
trap restore EXIT
trap 'exit 4' INT TERM HUP
f0=$(faults); echo "faults before $f0"
mkdir -p $C
LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64; N=$R/drv/$tag/libvulkan_panfrost.so
E=/storage/emulated/0/Android/data/com.totkrecompandroid/files; SB=$E/save-bench
echo "== 1 synthetic"
LD_LIBRARY_PATH=$LV timeout 60 $R/bin/vulkan_order $N all 50 2>/dev/null | grep -E 'ORDER|VIEW'
echo "lost: $(LD_LIBRARY_PATH=$LV PANVK_G2_DIAGNOSTICS=1 KBASE_CSF_TEST_LOST=20 timeout 9 $R/bin/vulkan_order $N lost 2>/dev/null | grep -E 'ORDER|LOST' | tr '\n' ';')"
echo "hostimport: $(LD_LIBRARY_PATH=$LV PANVK_G2_HOST_IMPORT=3 timeout 200 $R/bin/vulkan_hostimport $N 16 4 2>/dev/null | grep -E 'DIRTY|UBO|RESULT' | tr '\n' ';')"
echo "vtdep: $(LD_LIBRARY_PATH=$LV timeout 100 $R/bin/vulkan_vtdep $N 6 20000 2>/dev/null | grep RESULT)"
[ "$(faults)" = "$f0" ] || { echo "fault, stop"; exit 5; }
REGRESS_SUITES=depthrb sh regress.sh vendor > /dev/null 2>&1; echo "depthrb vendor: $(cut -d' ' -f1,2 $D/vendor.txt | tr '\n' ';') faults=$(faults)"
REGRESS_SUITES="msaa tiles depthrb" sh regress.sh $tag > /dev/null 2>&1
p=$(grep -c PASS $D/$tag.txt); x=$(grep -c FAIL $D/$tag.txt); echo "regress pass=$p fail=$x faults=$(faults) $(grep FAIL $D/$tag.txt | cut -d' ' -f1 | tr '\n' ' ')"
grep -v -E -- '-(rb|roundtrip) ' $D/$tag.txt | grep -q FAIL && { echo "regression failed, stop"; exit 5; }
[ "$p" -ge 36 ] && [ "$(faults)" = "$f0" ] || { echo "regression failed, stop"; exit 5; }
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
lb nw $tag; lb ow $old
for k in 1 2 3; do lb o$k $old; lb n$k $tag; done
timeout 30 am force-stop $P; cat $B > $S
echo "== 3 TOTK"
GPU_PAGES=1441792; WARM=85; SAMP=60; SHOTS=" "; export GPU_PAGES WARM SAMP SHOTS MOVE
SV=LARECOMP_SAVE_DIR=save-bench,LARECOMP_SAVE_SEED=save; E_=,LARECOMP_SETTINGS=bench.ini,LARECOMP_UNLOCKED_FPS=120
sed 's/^frame_rate = .*/frame_rate = unlocked/' $E/totkrecompandroid.ini > $E/bench.ini; chown $(stat -c %u:%g $E/totkrecompandroid.ini) $E/bench.ini; chmod 660 $E/bench.ini
turn() { # label tag env
  if pidof $P > /dev/null; then echo "LOR running, stop"; exit 3; fi
  rm -rf $SB; MOVE=1400:RSTICK_RIGHT:60000 sh $R/totkworld.sh gov $1 $2 $C $SV$3
  grep -q totkrecomp $C/$1-focus.txt || { echo "$1: game not in front, stop"; exit 6; }
  awk -v l=$1 '/^\[vk\] t=/ {t=substr($2,3)+0; if(t<87 || $4<1470) next; f=$5; n++; s+=f; if(!m||f<m)m=f; if(f>x)x=f} END {if(n) printf "%s turning: %d samples, mean %.2f, min %.1f, max %.1f fps\n",l,n,s/n,m,x}' $C/$1.log
  echo "$1 faults $(faults)"; [ "$(faults)" = "$f0" ] || { echo "fault in $1, stop"; exit 5; }; }
turn n1 $tag $E_; turn o1 $old $E_
echo "== 4 what limits Lookout Landing"
hold() { # keep the busiest thread on cpu8-9; the app sets its own affinity every second
  sleep 60; p=$(pidof com.totkrecompandroid); th=$(for d in /proc/$p/task/*; do echo "$(sed 's/.*) //' $d/stat | cut -d' ' -f12) ${d##*/}"; done | sort -rn | head -1 | cut -d' ' -f2)
  while [ -d /proc/$p/task/$th ]; do taskset -p 300 $th > /dev/null 2>&1; sleep 0.1; done; }
bs() { # label hz [hold]
  cp $R/totk-save-out/base.sav $E/save-out-base/save_0/slot_00/progress.sav
  [ -n "$3" ] && hold &
  WARM=110 SAMP=40 SHOTS=145 MOVE= DDR=9600000000 sh $R/totkworld.sh $2 $1 $tag $C LARECOMP_SAVE_DIR=save-out-base 2> /dev/null | grep -E 'fps_mean|clk|render|threads|WATCHDOG|early'
  grep -q totkrecomp $C/$1-focus.txt || { echo "$1: game not in front, stop"; exit 6; }
  [ "$(faults)" = "$f0" ] || { echo "fault in $1, stop"; exit 5; }; sleep 15; }
bs d1 gov; bs c1 gov hold; bs g1 1593600000; bs b1 1593600000 hold; bs d2 gov; bs c2 gov hold
