#!/system/bin/sh
# Kirby, same session: exp314 against exp315 (recording-thread CPU: per-thread vk_meta lookup cache, flush only the used
# part of the transient BO at EndCommandBuffer, last-hit hint in g2_ranges_add, cs_reserve_instrs fast path inlined),
# both at the defaults (vt.track 2274, two frames in flight), ABBA twice, then a CPU profile on exp315 (kprof.sh; the
# unstripped library is /root/syms/exp315.so in WSL).
# usage: sh k437.sh  (run detached; leaves exp315 in Eden's slot, Eden stopped, no debug props)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid $P > /dev/null; then echo busy; echo K437_DONE; exit 3; fi
[ -d $R/eden-before/gpu_driver ] || { echo "no eden-before"; echo K437_DONE; exit 2; }
inst() { sh edeninst.sh eden/$1.zip $2 | grep -E '^[0-9a-f]{32}|driver_path' | tr '\n' ' '; echo; }
run() { [ $(sh touched.sh) -ge 60 ] || { echo touched; echo K437_DONE; exit 4; }; sh krun.sh "$@"; sleep 20; }
i314() { inst exp314 panvk-mali-g2-exp314-bea3fed-6c29b077; }
i315() { inst exp315 panvk-mali-g2-exp315-35bbb2c-63a6a0a3; }
i314; run k437-314a; i315; run k437-315a; run k437-315b; i314; run k437-314b
run k437-314c; i315; run k437-315c; run k437-315d; i314; run k437-314d
i315; sh kprof.sh k437-prof 3; sleep 5
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
timeout 20 am force-stop $P; echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo K437_DONE
