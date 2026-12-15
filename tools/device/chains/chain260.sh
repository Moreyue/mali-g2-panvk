#!/system/bin/sh
# chain260 (exp192 vs vendor, 238.74 MHz, DDR 2750): where the GPU idle time goes (2.69 §89).
# At 238.74 MHz the GPU is idle ~3.8M cycles per frame with our driver and ~2.8M with the
# vendor's. Observation only, no switches: each b / v round also takes
#  - /proc schedstat of every thread of the game at 64 s and 92 s (CPU time per frame);
#  - a 4 s ftrace from 68 s: mali_gpu_active_cycle_counter, mali kcpu dma_fence init / signaled,
#    sched_switch of the four busiest game threads (chosen from a 2 s schedstat delta).
#   w0 b1 wv v1 b2 v2
# usage: sh chain260.sh <base spec>   e.g. exp192
R=/data/local/tmp/mali-g2; W=$R/sgtotk; T=/storage/emulated/0/Download/panvk-totk; C=$W/c260
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core; DL=/storage/emulated/0/Download
D=/storage/emulated/0/Download/panvk-regress
P=io.github.freefrank.lostodyssey
DDRSTEP=2750000000
cd $R; BS=${1:?base spec}; tag=${BS%%:*}; BP=$(echo "$BS" | cut -s -d: -f2- | tr : " ")
PI=debug.mesa.panvk.g2.promo.imm; KB=debug.mesa.pan.g2.kbits; ZP=debug.mesa.panvk.g2.zs.preload; ZH=debug.mesa.panvk.g2.zs.pre.hsr; DS=debug.mesa.panvk.g2.dump.spv; UI=debug.mesa.pan.g2.uniform.if; HS=debug.mesa.panvk.g2.hsr; HP=debug.mesa.panvk.g2.hsr.pass; HD=debug.mesa.panvk.g2.hsr.discard; EC=debug.mesa.panvk.g2.empty.clear; AC=debug.mesa.panvk.g2.anb.crc; IG=debug.mesa.panvk.g2.import.group; VN=debug.mesa.panvk.g2.vary.nofs; UN=debug.mesa.pan.g2.unroll; AR=debug.mesa.pan.g2.afbc.r32; AY=debug.mesa.pan.g2.afbc.ytr; LV=debug.mesa.pan.g2.link.vary; FC=debug.mesa.panvk.g2.afbc.crc; CI=debug.mesa.panvk.g2.crc.intersect; CB=debug.mesa.panvk.g2.crc.bpp; DG=debug.mesa.panvk.g2.diagnostics; UA=debug.mesa.panvk.g2.unused.att; TA=debug.mesa.panvk.g2.trace.after.s; TF=debug.mesa.pan.g2.tex.size.fau; DS=debug.mesa.panvk.g2.dump.spv; UI=debug.mesa.pan.g2.uniform.if; IS=debug.mesa.pan.g2.isel; EI=debug.mesa.pan.g2.empty.if; HM=debug.mesa.panvk.g2.hier.mask; FS=debug.mesa.pan.g2.fau.slots; CA=debug.mesa.pan.g2.cbuf.addr; FU=debug.mesa.pan.g2.fuse.csel; PD=debug.mesa.panvk.g2.bda.widen.never; KB2=debug.mesa.pan.g2.kbits; MP=debug.mesa.pan.g2.mediump; FW=debug.mesa.pan.g2.fold.frag.w; L3=debug.mesa.pan.g2.lut3; GV=debug.mesa.pan.g2.gcm.vn; NG=debug.mesa.panvk.g2.skip.noglobal; UP=debug.mesa.pan.g2.ubo.push; SP=debug.mesa.panvk.g2.barrier.skip.pairs
EV=/storage/emulated/0/Download/panvk-g2-driver-events.log
ALL="$UA $ZH $ZP $KB $PI $DS $HS $HP $HD $EC $UN $AR $AY $VN $LV $IG $AC $FC $CI $CB $DG $TA $TF $IS $DS $UI $EI $HM $FS $CA $FU $PD $MP $FW $L3 $GV $NG $SP $UP"
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN260_DONE; exit 3; fi
if pidof $P com.totkrecompandroid > /dev/null; then echo "game running, stop"; echo CHAIN260_DONE; exit 3; fi
if [ -n "$(pidof vulkan_unatt)" ]; then echo "leftover test process, stop"; echo CHAIN260_DONE; exit 3; fi
N=$R/drv/$tag/libvulkan_panfrost.so
[ -s $N ] || { echo "no driver"; echo CHAIN260_DONE; exit 2; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN260_DONE; exit 3; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
T0=$(cut -d. -f1 /proc/uptime)
# only lines stamped after the chain started (the kernel buffer keeps ~13 minutes)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() {
  timeout 30 am force-stop com.totkrecompandroid; timeout 30 am force-stop $P
  for p in $(pidof vulkan_unatt); do kill -9 $p; done
  pkill -f pinfreq.sh
  for p in $ALL; do setprop $p ""; done
  echo $hi > $G/max_freq; echo $lo > $G/min_freq
  echo 9600000000 > $DD/max_freq; echo 836000000 > $DD/min_freq
  cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || cat $R/lor-orig.so > $dd/libvulkan_panfrost.so
  cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so && echo "lib restored $(stat -c '%u %g %a' $dd/libvulkan_panfrost.so)" || echo "LIB RESTORE FAILED"
  rm -f /storage/emulated/0/Download/panvk-g2-driver-events.log
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"
  echo "ddr $(cat $DD/min_freq) $(cat $DD/max_freq) gpu $(cat $G/max_freq) $(cat $G/min_freq)"
  echo "dmesg $(faults)"
  tr_off
  echo CHAIN260_DONE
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
capture() { # label (runs in the background during a round)
  sleep 64; gp=$(pidof com.totkrecompandroid); [ -n "$gp" ] || return
  sst $gp > $C/$1-sst64.txt
  sleep 2; sst $gp > $C/$1-sst66.txt
  top=$(awk 'NR==FNR{a[$1]=$2; next} {print $2-a[$1], $1}' $C/$1-sst64.txt $C/$1-sst66.txt | sort -rn | head -4 | awk '{print $2}')
  fl=$(for t in $top; do printf "prev_pid == %s || next_pid == %s || " $t $t; done | sed 's/ || $//')
  echo 0 > $TR/tracing_on; echo > $TR/trace; echo 8192 > $TR/buffer_size_kb
  echo "$fl" > $TR/events/sched/sched_switch/filter
  echo 'driver == "mali"' > $TR/events/dma_fence/dma_fence_init/filter
  echo 'driver == "mali"' > $TR/events/dma_fence/dma_fence_signaled/filter
  for e in mali/mali_gpu_active_cycle_counter dma_fence/dma_fence_init dma_fence/dma_fence_signaled sched/sched_switch; do
    echo 1 > $TR/events/$e/enable
  done
  sleep 1; echo 1 > $TR/tracing_on; sleep 4; echo 0 > $TR/tracing_on
  echo "top $top" > $C/$1-trace.txt; cat $TR/trace >> $C/$1-trace.txt
  tr_off
  sleep 20; sst $gp > $C/$1-sst92.txt
}
trap restore EXIT
trap 'exit 4' INT TERM HUP
f0=$(faults); echo "faults before $f0"
mkdir -p $C
echo "== 2 TOTK 238.74 MHz, DDR held at $DDRSTEP"
one() { # hz label spec
  sh $R/pinfreq.sh $DDRSTEP 112 0 $DD > /dev/null 2>&1 &
  case $2 in b?|v?) capture $2 & ;; esac
  sh totkab2.sh $1 $2:$3 2>&1 | grep -E "fps_mean|skipped" | cut -c1-110
  lf=$(ls -t $T/*-*.log 2>/dev/null | head -1)
  echo "$2 skipped_after60=$(grep "\[vk\] t=" $lf | awk '{for(i=1;i<=NF;i++){if($i~/^t=/)t=substr($i,3)+0; if($i=="skipped")s=$(i-1)} if(t>60) S+=s} END{print S+0}') log=$(basename $lf)"
  z=$(wc -c < $T/$2.png)
  echo "$2 shot=$z faults=$(faults)"
  for i in 1 2 3 4 5; do cp $T/$2-cnt$i.json $C/ 2>/dev/null; rm -f $T/$2-cnt$i.json; done
  case $2 in b1|v1) cp $T/$2.png $C/shot-$2.png ;; *) [ "$z" -lt 3000000 ] && cp $T/$2.png $C/dark-$2.png ;; esac
  rm -f $T/$2.png
  for p in $ALL; do setprop $p ""; done
  wait
  [ "$(faults)" = "$f0" ] || { echo "fault in $2, stop"; exit 5; }
  if pidof $P > /dev/null; then echo "LOR running, stop"; exit 3; fi
}
timeout 30 am force-stop com.totkrecompandroid
echo 836000000 > $DD/min_freq
F=238740000
one $F w0 $BS
one $F b1 $BS; one $F wv vendor; one $F v1 vendor; one $F b2 $BS; one $F v2 vendor
