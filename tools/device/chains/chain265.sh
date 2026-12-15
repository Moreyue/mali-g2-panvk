#!/system/bin/sh
# chain265 (exp198 vs vendor; 238.74 MHz, DDR 2750, CPU policy4 held at 1804.8 MHz): fps with
# the mid cluster's frequency fixed (2.69 §90). chain264: Thread-9 needs about the same cycles a
# frame with either driver but runs at 1.53-1.60 GHz with ours and 1.70-1.79 with the vendor's
# (xres governor follows load). p / v rounds: 5 s simpleperf stat on Thread-9 at 66 s.
# Observation only.  w0 p1 v1 p2 v2 p3 v3
# usage: sh chain265.sh <base spec>   e.g. exp198
R=/data/local/tmp/mali-g2; W=$R/sgtotk; T=/storage/emulated/0/Download/panvk-totk; C=$W/c265
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core; DL=/storage/emulated/0/Download
D=/storage/emulated/0/Download/panvk-regress
P=io.github.freefrank.lostodyssey
DDRSTEP=2750000000
cd $R; BS=${1:?base spec}; tag=${BS%%:*}; BP=$(echo "$BS" | cut -s -d: -f2- | tr : " ")
PI=debug.mesa.panvk.g2.promo.imm; KB=debug.mesa.pan.g2.kbits; ZP=debug.mesa.panvk.g2.zs.preload; ZH=debug.mesa.panvk.g2.zs.pre.hsr; DS=debug.mesa.panvk.g2.dump.spv; UI=debug.mesa.pan.g2.uniform.if; HS=debug.mesa.panvk.g2.hsr; HP=debug.mesa.panvk.g2.hsr.pass; HD=debug.mesa.panvk.g2.hsr.discard; EC=debug.mesa.panvk.g2.empty.clear; AC=debug.mesa.panvk.g2.anb.crc; IG=debug.mesa.panvk.g2.import.group; VN=debug.mesa.panvk.g2.vary.nofs; UN=debug.mesa.pan.g2.unroll; AR=debug.mesa.pan.g2.afbc.r32; AY=debug.mesa.pan.g2.afbc.ytr; LV=debug.mesa.pan.g2.link.vary; FC=debug.mesa.panvk.g2.afbc.crc; CI=debug.mesa.panvk.g2.crc.intersect; CB=debug.mesa.panvk.g2.crc.bpp; DG=debug.mesa.panvk.g2.diagnostics; UA=debug.mesa.panvk.g2.unused.att; TA=debug.mesa.panvk.g2.trace.after.s; TF=debug.mesa.pan.g2.tex.size.fau; DS=debug.mesa.panvk.g2.dump.spv; UI=debug.mesa.pan.g2.uniform.if; IS=debug.mesa.pan.g2.isel; EI=debug.mesa.pan.g2.empty.if; HM=debug.mesa.panvk.g2.hier.mask; FS=debug.mesa.pan.g2.fau.slots; CA=debug.mesa.pan.g2.cbuf.addr; FU=debug.mesa.pan.g2.fuse.csel; PD=debug.mesa.panvk.g2.bda.widen.never; KB2=debug.mesa.pan.g2.kbits; MP=debug.mesa.pan.g2.mediump; FW=debug.mesa.pan.g2.fold.frag.w; L3=debug.mesa.pan.g2.lut3; GV=debug.mesa.pan.g2.gcm.vn; NG=debug.mesa.panvk.g2.skip.noglobal; UP=debug.mesa.pan.g2.ubo.push; SP=debug.mesa.panvk.g2.barrier.skip.pairs
EV=/storage/emulated/0/Download/panvk-g2-driver-events.log
ALL="$UA $ZH $ZP $KB $PI $DS $HS $HP $HD $EC $UN $AR $AY $VN $LV $IG $AC $FC $CI $CB $DG $TA $TF $IS $DS $UI $EI $HM $FS $CA $FU $PD $MP $FW $L3 $GV $NG $SP $UP"
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN265_DONE; exit 3; fi
if pidof $P com.totkrecompandroid > /dev/null; then echo "game running, stop"; echo CHAIN265_DONE; exit 3; fi
if [ -n "$(pidof vulkan_unatt)" ]; then echo "leftover test process, stop"; echo CHAIN265_DONE; exit 3; fi
N=$R/drv/$tag/libvulkan_panfrost.so
[ -s $N ] || { echo "no driver"; echo CHAIN265_DONE; exit 2; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN265_DONE; exit 3; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
C4=/sys/devices/system/cpu/cpufreq/policy4; c4lo=$(cat $C4/scaling_min_freq); c4hi=$(cat $C4/scaling_max_freq)
T0=$(cut -d. -f1 /proc/uptime)
# only lines stamped after the chain started (the kernel buffer keeps ~13 minutes)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() {
  timeout 30 am force-stop com.totkrecompandroid; timeout 30 am force-stop $P
  for p in $(pidof vulkan_unatt); do kill -9 $p; done
  pkill -f pinfreq.sh
  for p in $ALL; do setprop $p ""; done
  echo $hi > $G/max_freq; echo $lo > $G/min_freq
  echo $c4lo > $C4/scaling_min_freq; echo $c4hi > $C4/scaling_max_freq; echo "cpu4 $(cat $C4/scaling_min_freq) $(cat $C4/scaling_max_freq)"
  echo 9600000000 > $DD/max_freq; echo 836000000 > $DD/min_freq
  cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || cat $R/lor-orig.so > $dd/libvulkan_panfrost.so
  cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so && echo "lib restored $(stat -c '%u %g %a' $dd/libvulkan_panfrost.so)" || echo "LIB RESTORE FAILED"
  rm -f /storage/emulated/0/Download/panvk-g2-driver-events.log
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"
  echo "ddr $(cat $DD/min_freq) $(cat $DD/max_freq) gpu $(cat $G/max_freq) $(cat $G/min_freq)"
  echo "dmesg $(faults)"
  pkill -f 'simpleperf record' 2>/dev/null; rm -f $R/perf-c265.data
  echo CHAIN265_DONE
}
TR=/sys/kernel/tracing
tr_off() {
  echo 0 > $TR/tracing_on
  for e in mali/mali_gpu_active_cycle_counter dma_fence/dma_fence_init dma_fence/dma_fence_signaled sched/sched_switch; do
    echo 0 > $TR/events/$e/enable; echo 0 > $TR/events/$e/filter
  done
  echo > $TR/trace; echo 1408 > $TR/buffer_size_kb
}
sst() { # pid -> "tid run_ns wait_ns slices comm" per thread
  for t in /proc/$1/task/*; do echo "${t##*/} $(cat $t/schedstat 2>/dev/null) $(tr ' ' _ < $t/comm 2>/dev/null)"; done
}
capture() { # label
  sleep 66; gp=$(pidof com.totkrecompandroid); [ -n "$gp" ] || return
  tid=""; for t in /proc/$gp/task/*; do [ "$(cat $t/comm 2>/dev/null)" = "Thread-9" ] && tid=${t##*/}; done
  [ -n "$tid" ] || return
  for p in /sys/devices/system/cpu/cpufreq/policy*; do cat $p/stats/time_in_state; echo "== $p"; done > $C/$1-cpufreq0.txt 2>/dev/null
  sst $gp > $C/$1-sst66.txt
  simpleperf stat -t $tid -e cpu-cycles,instructions,raw-l3d-cache-refill,raw-ll-cache-miss-rd,raw-stall-backend-mem,raw-bus-access --duration 5 > $C/$1-stat.txt 2>&1
  echo "tid $tid cpu $(cat /sys/devices/system/cpu/cpufreq/policy*/scaling_cur_freq | tr '\n' ' ') c4 $(cat $C4/scaling_min_freq) $(cat $C4/scaling_max_freq)" > $C/$1-rec.log
  sst $gp > $C/$1-sst76.txt
  for p in /sys/devices/system/cpu/cpufreq/policy*; do cat $p/stats/time_in_state; echo "== $p"; done > $C/$1-cpufreq1.txt 2>/dev/null
  rm -f $R/perf-c265.data
}
trap restore EXIT
trap 'exit 4' INT TERM HUP
f0=$(faults); echo "faults before $f0"
mkdir -p $C
echo "== 2 TOTK 238.74 MHz, DDR held at $DDRSTEP"
one() { # hz label spec
  sh $R/pinfreq.sh $DDRSTEP 112 0 $DD > /dev/null 2>&1 &
  case $2 in p?|v?) capture $2 & ;; esac
  sh totkab2.sh $1 $2:$3 2>&1 | grep -E "fps_mean|skipped" | cut -c1-110
  lf=$(ls -t $T/*-*.log 2>/dev/null | head -1)
  echo "$2 skipped_after60=$(grep "\[vk\] t=" $lf | awk '{for(i=1;i<=NF;i++){if($i~/^t=/)t=substr($i,3)+0; if($i=="skipped")s=$(i-1)} if(t>60) S+=s} END{print S+0}') log=$(basename $lf)"
  z=$(wc -c < $T/$2.png)
  echo "$2 shot=$z faults=$(faults)"
  for i in 1 2 3 4 5; do cp $T/$2-cnt$i.json $C/ 2>/dev/null; rm -f $T/$2-cnt$i.json; done
  case $2 in p1|v1) cp $T/$2.png $C/shot-$2.png ;; *) [ "$z" -lt 3000000 ] && cp $T/$2.png $C/dark-$2.png ;; esac
  rm -f $T/$2.png
  for p in $ALL; do setprop $p ""; done
  wait
  [ "$(faults)" = "$f0" ] || { echo "fault in $2, stop"; exit 5; }
  if pidof $P > /dev/null; then echo "LOR running, stop"; exit 3; fi
}
timeout 30 am force-stop com.totkrecompandroid
echo 836000000 > $DD/min_freq
F=238740000
echo 1804800 > $C4/scaling_max_freq; echo 1804800 > $C4/scaling_min_freq; echo 1804800 > $C4/scaling_max_freq
echo "cpu4 held $(cat $C4/scaling_min_freq) $(cat $C4/scaling_max_freq)"
one $F w0 $BS
one $F p1 $BS; one $F v1 vendor; one $F p2 $BS; one $F v2 vendor; one $F p3 $BS; one $F v3 vendor
