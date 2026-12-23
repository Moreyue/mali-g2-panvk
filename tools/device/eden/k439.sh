#!/system/bin/sh
# Kirby on exp317: k438 showed that cutting GPU cycles per frame lowers the GPU clock more than it raises the frame rate
# (21: -21% cycles, +4% fps, ~1330 MHz; 15: -63% cycles, +23% fps, ~800 MHz). Pin the GPU at 1593.6 MHz for def / 21 / 15
# to see cycles against fps without the governor, then on 15 (unpinned) spin 3 us a draw and 3 frames in flight to see
# what holds it near 47 fps. Images come out wrong with price.att; fps and counters are what count.
# usage: sh k439.sh  (run detached; leaves exp317 in Eden's slot, Eden stopped, no debug props, GPU limits restored)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; G=/sys/class/devfreq/gpufreq_core; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid $P > /dev/null; then echo busy; echo K439_DONE; exit 3; fi
[ -d $R/eden-before/gpu_driver ] || { echo "no eden-before"; echo K439_DONE; exit 2; }
lo=$(tr ' ' '\n' < $G/available_frequencies | grep . | sort -n | head -1); hi=$(tr ' ' '\n' < $G/available_frequencies | grep . | sort -n | tail -1)
restore() { pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq
  for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done; timeout 20 am force-stop $P
  echo "gpu $(cat $G/min_freq) $(cat $G/max_freq) props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo K439_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
run() { [ $(sh touched.sh) -ge 60 ] || { echo touched; exit 4; }; sh krun.sh "$@"; sleep 20; }
pin() { sh pinfreq.sh 1593600000 150 > /dev/null 2>&1 & run "$@"; pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq; sleep 10; }
sh edeninst.sh eden/exp317.zip panvk-mali-g2-exp317-0aaf473-61b2c453 | grep -E '^[0-9a-f]{32}|driver_path' | tr '\n' ' '; echo
for r in a b; do pin k439-pdef$r; pin k439-p21$r g2.price.att=21; pin k439-p15$r g2.price.att=15; done
run k439-p15c g2.price.att=15; run k439-p15s3 g2.price.att=15 g2.spin.draw.ns=3000
run k439-p15f3 g2.price.att=15 kbase.inflight.frames=3
