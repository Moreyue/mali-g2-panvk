#!/system/bin/sh
# Kirby, same session: exp314 against exp316 (recording-thread CPU: per-thread vk_meta lookup cache, flush only the used
# part of the transient BO at EndCommandBuffer, last-hit hint in g2_ranges_add, cs_reserve_instrs fast path inlined; exp316 adds a per-thread memo of the barrier access-mask filters and inlines the cs_flush_load_to check),
# both at the defaults (vt.track 2274, two frames in flight), ABBA twice, then a CPU profile on exp316 (kprof.sh; the
# unstripped library is /root/syms/exp316.so in WSL), then exp316 ABAB against g2.unused.att=7 (bit 2: a colour attachment
# no draw writes or reads is neither preloaded nor written back; Kirby has ~125 six-target G-buffer passes a frame).
# usage: sh k437.sh  (run detached; leaves exp316 in Eden's slot, Eden stopped, no debug props)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid $P > /dev/null; then echo busy; echo K437_DONE; exit 3; fi
[ -d $R/eden-before/gpu_driver ] || { echo "no eden-before"; echo K437_DONE; exit 2; }
inst() { sh edeninst.sh eden/$1.zip $2 | grep -E '^[0-9a-f]{32}|driver_path' | tr '\n' ' '; echo; }
run() { [ $(sh touched.sh) -ge 60 ] || { echo touched; echo K437_DONE; exit 4; }; sh krun.sh "$@"; sleep 20; }
i314() { inst exp314 panvk-mali-g2-exp314-bea3fed-6c29b077; }
i316() { inst exp316 panvk-mali-g2-exp316-0fce9d7-b253d3ed; }
i314; run k437-314a; i316; run k437-316a; run k437-316b; i314; run k437-314b
run k437-314c; i316; run k437-316c; run k437-316d; i314; run k437-314d
i316; sh kprof.sh k437-prof 3; sleep 5
run k437-316e; run k437-ua7a g2.unused.att=7; run k437-316f; run k437-ua7b g2.unused.att=7
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
timeout 20 am force-stop $P; echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo K437_DONE
