#!/system/bin/sh
# chain273 (exp202, 238.74 MHz, DDR 2750): GPU timeline of our queues from u_trace
# (MESA_GPU_TRACES=print_csv), to see how much the vertex/tiler, fragment and compute subqueues
# overlap and where they sit idle (2.69 §94). exp201 tags render / barrier end events with the
# subqueue. Each traced round keeps a 10 s window (70-80 s after the first event) of
# "subqueue kind begin_ns end_ns" intervals in $C/<label>-iv.txt; the raw csv is deleted.
# w0 (untraced, warms the shader cache) t1 q1 t2   (q = BARRIER_SKIP_PAIRS=2, unsafe, measurement)
# usage: sh chain273.sh <base spec>   e.g. exp202
# exp202: u_trace now works on kbase (the submission flushes the traces and the reader waits
# for the kbase sequence number); chain272 got empty traces with exp201.
R=/data/local/tmp/mali-g2; W=$R/sgtotk; T=/storage/emulated/0/Download/panvk-totk; C=$W/c273
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core; DL=/storage/emulated/0/Download
D=/storage/emulated/0/Download/panvk-regress
P=io.github.freefrank.lostodyssey
DDRSTEP=2750000000
cd $R; BS=${1:?base spec}; tag=${BS%%:*}; BP=$(echo "$BS" | cut -s -d: -f2- | tr : " ")
PI=debug.mesa.panvk.g2.promo.imm; KB=debug.mesa.pan.g2.kbits; ZP=debug.mesa.panvk.g2.zs.preload; ZH=debug.mesa.panvk.g2.zs.pre.hsr; DS=debug.mesa.panvk.g2.dump.spv; UI=debug.mesa.pan.g2.uniform.if; HS=debug.mesa.panvk.g2.hsr; HP=debug.mesa.panvk.g2.hsr.pass; HD=debug.mesa.panvk.g2.hsr.discard; EC=debug.mesa.panvk.g2.empty.clear; AC=debug.mesa.panvk.g2.anb.crc; IG=debug.mesa.panvk.g2.import.group; VN=debug.mesa.panvk.g2.vary.nofs; UN=debug.mesa.pan.g2.unroll; AR=debug.mesa.pan.g2.afbc.r32; AY=debug.mesa.pan.g2.afbc.ytr; LV=debug.mesa.pan.g2.link.vary; FC=debug.mesa.panvk.g2.afbc.crc; CI=debug.mesa.panvk.g2.crc.intersect; CB=debug.mesa.panvk.g2.crc.bpp; DG=debug.mesa.panvk.g2.diagnostics; UA=debug.mesa.panvk.g2.unused.att; TA=debug.mesa.panvk.g2.trace.after.s; TF=debug.mesa.pan.g2.tex.size.fau; DS=debug.mesa.panvk.g2.dump.spv; UI=debug.mesa.pan.g2.uniform.if; IS=debug.mesa.pan.g2.isel; EI=debug.mesa.pan.g2.empty.if; HM=debug.mesa.panvk.g2.hier.mask; FS=debug.mesa.pan.g2.fau.slots; CA=debug.mesa.pan.g2.cbuf.addr; FU=debug.mesa.pan.g2.fuse.csel; PD=debug.mesa.panvk.g2.bda.widen.never; KB2=debug.mesa.pan.g2.kbits; MP=debug.mesa.pan.g2.mediump; FW=debug.mesa.pan.g2.fold.frag.w; L3=debug.mesa.pan.g2.lut3; GV=debug.mesa.pan.g2.gcm.vn; NG=debug.mesa.panvk.g2.skip.noglobal; UP=debug.mesa.pan.g2.ubo.push; SP=debug.mesa.panvk.g2.barrier.skip.pairs; WP=debug.mesa.panvk.kbase.wait.poll; GT=debug.mesa.gpu.traces; GF=debug.mesa.gpu.tracefile; CM=debug.mesa.panvk.utrace.clone.mem.size
EV=/storage/emulated/0/Download/panvk-g2-driver-events.log
ALL="$UA $ZH $ZP $KB $PI $DS $HS $HP $HD $EC $UN $AR $AY $VN $LV $IG $AC $FC $CI $CB $DG $TA $TF $IS $DS $UI $EI $HM $FS $CA $FU $PD $MP $FW $L3 $GV $NG $SP $UP $WP $GT $GF $CM"
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN273_DONE; exit 3; fi
if pidof $P com.totkrecompandroid > /dev/null; then echo "game running, stop"; echo CHAIN273_DONE; exit 3; fi
if [ -n "$(pidof vulkan_unatt)" ]; then echo "leftover test process, stop"; echo CHAIN273_DONE; exit 3; fi
N=$R/drv/$tag/libvulkan_panfrost.so
[ -s $N ] || { echo "no driver"; echo CHAIN273_DONE; exit 2; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN273_DONE; exit 3; }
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
  pkill -f 'simpleperf record' 2>/dev/null; rm -f $R/perf-c273.data $UT/ut-*.csv
  echo CHAIN273_DONE
}
UT=/data/user/0/com.totkrecompandroid/files; TR=/sys/kernel/tracing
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
  echo "tid $tid cpu $(cat /sys/devices/system/cpu/cpufreq/policy*/scaling_cur_freq | tr '\n' ' ')" > $C/$1-rec.log
  sst $gp > $C/$1-sst76.txt
  for p in /sys/devices/system/cpu/cpufreq/policy*; do cat $p/stats/time_in_state; echo "== $p"; done > $C/$1-cpufreq1.txt 2>/dev/null
  rm -f $R/perf-c273.data $UT/ut-*.csv
}
iv() { # label: trace csv -> 10 s of intervals
  f=$(ls -t $UT/ut-*.csv 2>/dev/null | head -1)
  [ -n "$f" ] || { echo "$1 no trace"; return; }
  echo "$1 trace $(wc -c < $f) bytes"
  awk -F, -v out=$C/$1-iv.txt '
    function flush(   i, q) {
      q = bq; if (q < 0) q = 9
      for (i = 1; i <= n; i++) print q, ev[i] > out
      n = 0; bq = -1
    }
    { key = $1 "," $2; ns = $3 + 0; if (t0 == 0) t0 = ns
      if (key != last) { flush(); last = key }
      if (ns < t0 + 70e9 || ns > t0 + 80e9) next
      tp = $4
      if (tp ~ /^end_render/ && match($0, /flags=0x[0-9a-f]+/)) { v = substr($0, RSTART + 8, RLENGTH - 8); bq = int(hex(v) / 268435456) % 4 }
      if (tp ~ /^end_barrier/ && match($0, /sync_wait=0x[0-9a-f]+/)) { v = substr($0, RSTART + 12, RLENGTH - 12); bq = int(hex(v) / 16) % 4 }
      if (tp ~ /dispatch/) bq = 2
      ev[++n] = tp " " ns }
    function hex(s,   i, c, r) { r = 0; s = tolower(s); for (i = 1; i <= length(s); i++) { c = index("0123456789abcdef", substr(s, i, 1)) - 1; r = r * 16 + c } return r }
    END { flush() }' $f
  echo "$1 iv $(wc -l < $C/$1-iv.txt) lines"
  rm -f $UT/ut-*.csv
}
trap restore EXIT
trap 'exit 4' INT TERM HUP
f0=$(faults); echo "faults before $f0"
mkdir -p $C
echo "== 2 TOTK 238.74 MHz, DDR held at $DDRSTEP"
one() { # hz label spec
  sh $R/pinfreq.sh $DDRSTEP 112 0 $DD > /dev/null 2>&1 &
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
  case $2 in t?|q?) iv $2 ;; esac
  [ "$(faults)" = "$f0" ] || { echo "fault in $2, stop"; exit 5; }
  if pidof $P > /dev/null; then echo "LOR running, stop"; exit 3; fi
}
timeout 30 am force-stop com.totkrecompandroid
echo 836000000 > $DD/min_freq
F=238740000
TRC=$GT=print_csv:$GF=$UT/ut-%p.csv:$CM=67108864
one $F w0 $BS
one $F t1 $BS:$TRC; one $F q1 $BS:$TRC:$SP=2; one $F t2 $BS:$TRC
