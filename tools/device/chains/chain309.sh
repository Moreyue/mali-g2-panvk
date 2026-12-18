#!/system/bin/sh
# chain309 (exp221): what a deferred varying shader costs the fragment phase, per multiply-add and per uniform read
# (fixtures/tiles_vcost.vert, 2.69 section 129). 13824 vertices in 64 bytes of varyings, 128x128, GPU 979.2 MHz, DDR at
# least 2750 MHz. l = deferred (PANVK_G2_EARLY_VS=0), e = early (1), v = vendor. usage: sh chain309.sh exp221
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c309; DL=/storage/emulated/0/Download; S=$R/shaders; V=$R/vcost
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core
cd $R; tag=${1:?tag}; N=$R/drv/$tag/libvulkan_panfrost.so
if pgrep -f 'lorbench|totkab|totkbench|chain308' > /dev/null; then echo "another chain is running"; echo CHAIN309_DONE; exit 3; fi
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid > /dev/null; then echo "game running, stop"; echo CHAIN309_DONE; exit 3; fi
[ -f $N ] || { echo "no driver"; echo CHAIN309_DONE; exit 4; }
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
trap 'echo $hi > $G/max_freq; echo $lo > $G/min_freq; echo 836000000 > $DD/min_freq; echo "restored gpu $(cat $G/min_freq) $(cat $G/max_freq) ddr $(cat $DD/min_freq)"; echo CHAIN309_DONE' EXIT
trap 'exit 1' HUP INT TERM
f0=$(faults); echo "faults before $f0"; mkdir -p $C
echo 979200000 > $G/max_freq; echo 979200000 > $G/min_freq; echo 979200000 > $G/max_freq; echo 2750000000 > $DD/min_freq
export LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64
run() { # out driver shader frames early passes
  env PANVK_G2_EARLY_VS=$5 MALI_G2_TILES_BINDING=2 MALI_G2_TILES_UBO_SIZE=4096 MALI_G2_TILES_VERTICES=13824 \
    MALI_G2_TILES_NO_BARRIER=1 MALI_G2_TILES_TIMING=1 MALI_G2_TILES_PASSES=$6 timeout 120 $V/vulkan_tiles_vc $2 \
    $S/${COMP:-tiles_sample_b2.comp.spv} 128 128 $4 37 $V/$3 $V/vc.frag.spv > $1 2>&1
}
med() { grep -oE 'render_median_us=[0-9.]+' $1 | cut -d= -f2; }
for k in ${2:-a0 a128 a256 a512 a1024 a2048 d16 d32 d64 s16 s32 s64 a512d32 a512s32}; do for m in l e v; do
  case $m in l) d=$N; e=0 ;; e) d=$N; e=1 ;; v) d=/vendor/lib64/hw/vulkan.mali.so; e=0 ;; esac
  run $C/$m-$k.cal $d vc_$k.vert.spv 60 $e 20; u=$(med $C/$m-$k.cal)
  [ -n "$u" ] || { echo "$m $k no result: $(tail -2 $C/$m-$k.cal | cut -c1-200)"; exit 7; }
  # vulkan_tiles takes at most 1000 frames: 900 frames, passes per frame for about 10 s
  n=$(awk -v u=$u 'BEGIN{n=int(10e6/900/(u/20)+1); if(n>3000)n=3000; print n}')
  run $C/$m-$k.out $d vc_$k.vert.spv 900 $e $n &
  sleep 1.5; $R/bin/counter_percore > $C/$m-$k-cnt.json 2>/dev/null; pidof vulkan_tiles_vc > /dev/null && s=busy || s=ENDED; wait
  echo "$m $k us=$(med $C/$m-$k.out) passes=$n $s faults $(faults)"
  [ "$(faults)" = "$f0" ] || { echo "fault in $m $k, stop"; exit 5; }
done; done
