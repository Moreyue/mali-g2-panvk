#!/system/bin/sh
# Kirby on exp314 (VT_TRACK default 2274, two frames in flight) with no properties: two runs (krun.sh logs the vt.track the driver took) ABAB against 3 us
# of spinning per draw (does recording time still cost frames with two frames in flight?), a CPU
# profile (kprof.sh; the unstripped library is /root/syms/exp314.so in WSL), one diagnostic run.
# usage: sh k434.sh  (run detached; leaves exp314 in Eden's slot, Eden stopped, no debug props)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid $P > /dev/null; then echo busy; echo K434_DONE; exit 3; fi
[ -d $R/eden-before/gpu_driver ] || { echo "no eden-before"; echo K434_DONE; exit 2; }
run() { [ $(sh touched.sh) -ge 60 ] || { echo touched; echo K434_DONE; exit 4; }; sh krun.sh "$@"; sleep 20; }
sh edeninst.sh eden/exp314.zip panvk-mali-g2-exp314-bea3fed-6c29b077 | grep -E '^[0-9a-f]{32}|driver_path' | tr '\n' ' '; echo
run k434-314a; run k434-s3a g2.spin.draw.ns=3000; run k434-314b; run k434-s3b g2.spin.draw.ns=3000; sh kprof.sh k434-prof 3; sleep 15; sh kdiag2.sh k434-314d; sleep 5
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
timeout 20 am force-stop $P; echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo K434_DONE
