#!/system/bin/sh
# Kirby pricing on exp313 (exp312 + PANVK_G2_SPIN_DRAW_NS): does CPU time on the thread that records (Eden's VulkanWorker,
# 87% of it in the driver) cost frame rate? Spin 3 us on every draw (~1100 a frame, ~3.4 ms), ABAB against none; then
# the same pair with the GPU pinned at 1593.6 MHz (pinfreq.sh), which also tells what a faster GPU would give; before
# that, 2 and 3 frames of submissions in flight instead of 1.
# usage: sh k435.sh  (run detached; leaves exp313 in Eden's slot, Eden stopped, no debug props, GPU limits restored)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; G=/sys/class/devfreq/gpufreq_core; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid $P > /dev/null; then echo busy; echo K435_DONE; exit 3; fi
[ -d $R/eden-before/gpu_driver ] || { echo "no eden-before"; echo K435_DONE; exit 2; }
lo=$(tr ' ' '\n' < $G/available_frequencies | grep . | sort -n | head -1); hi=$(tr ' ' '\n' < $G/available_frequencies | grep . | sort -n | tail -1)
restore() { pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq
  for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done; timeout 20 am force-stop $P
  echo "gpu $(cat $G/min_freq) $(cat $G/max_freq) props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo K435_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
# exp311's event change is not validated yet when this runs: every run keeps the old event behaviour.
run() { [ $(sh touched.sh) -ge 60 ] || { echo touched; exit 4; }; sh krun.sh "$@" g2.event.lazy=0; sleep 20; }
pin() { sh pinfreq.sh 1593600000 150 > /dev/null 2>&1 & run "$@"; pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq; sleep 10; }
sh edeninst.sh eden/exp313.zip panvk-mali-g2-exp313-7727002-115288a3 | grep -E '^[0-9a-f]{32}|driver_path' | tr '\n' ' '; echo
# In flight: submissions are held to one frame's worth (kbase.inflight.frames 1); the recording thread spends ~39% of its
# time blocked in vkQueueSubmit on that limit (submitstat blocked_share).
run k435-a; run k435-f2a kbase.inflight.frames=2; run k435-f3a kbase.inflight.frames=3; run k435-b
run k435-f2b kbase.inflight.frames=2; run k435-f3b kbase.inflight.frames=3
run k435-s3a g2.spin.draw.ns=3000; run k435-c; run k435-s3b g2.spin.draw.ns=3000
pin k435-pin; pin k435-pin-s3 g2.spin.draw.ns=3000
