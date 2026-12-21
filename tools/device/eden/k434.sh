#!/system/bin/sh
# Kirby on exp312 (VT_TRACK default 2274) with no properties: two runs (krun.sh logs the vt.track the driver took), a CPU
# profile (kprof.sh; the unstripped library is tools/work/builds/exp312/libvulkan_panfrost.unstripped.so), one diagnostic run.
# usage: sh k434.sh  (run detached; leaves exp312 in Eden's slot, Eden stopped, no debug props)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid $P > /dev/null; then echo busy; echo K434_DONE; exit 3; fi
[ -d $R/eden-before/gpu_driver ] || { echo "no eden-before"; echo K434_DONE; exit 2; }
run() { [ $(sh touched.sh) -ge 60 ] || { echo touched; echo K434_DONE; exit 4; }; sh krun.sh "$@"; sleep 20; }
sh edeninst.sh eden/exp312.zip panvk-mali-g2-exp312-827eb62-9939b834 | grep -E '^[0-9a-f]{32}|driver_path' | tr '\n' ' '; echo
run k434-312a; run k434-312b; sh kprof.sh k434-prof 3; sleep 15; sh kdiag2.sh k434-312d; sleep 5
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
timeout 20 am force-stop $P; echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo K434_DONE
