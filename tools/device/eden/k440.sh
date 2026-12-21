#!/system/bin/sh
# Kirby, same session: exp316 against exp318 (exp318: with VT_TRACK bit 11 a buffer copy no longer goes ahead of
# fragment work into what the vertex shaders of its draws read, or their vertex and index buffers: v15 shades varyings
# when the fragment subqueue gets to a draw). ABBA twice at the defaults, a CPU profile on exp318 (kprof.sh; the
# unstripped library is /root/syms/exp318.so in WSL), then one diagnostic run on each (cftrack: copies that skip the
# fragment wait, and why the others wait).
# usage: sh k440.sh  (run detached; leaves exp318 in Eden's slot, Eden stopped, no debug props)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid $P > /dev/null; then echo busy; echo K440_DONE; exit 3; fi
[ -d $R/eden-before/gpu_driver ] || { echo "no eden-before"; echo K440_DONE; exit 2; }
inst() { sh edeninst.sh eden/$1.zip $2 | grep -E '^[0-9a-f]{32}|driver_path' | tr '\n' ' '; echo; }
run() { [ $(sh touched.sh) -ge 60 ] || { echo touched; echo K440_DONE; exit 4; }; sh krun.sh "$@"; sleep 20; }
i316() { inst exp316 panvk-mali-g2-exp316-0fce9d7-b253d3ed; }
i318() { inst exp318 panvk-mali-g2-exp318-5810e5f-2294fb2d; }
i316; run k440-316a; i318; run k440-318a; run k440-318b; i316; run k440-316b
run k440-316c; i318; run k440-318c; run k440-318d; i316; run k440-316d
sh kdiag2.sh k440-d316; sleep 5; i318; sh kdiag2.sh k440-d318; sleep 5
sh kprof.sh k440-prof 3; sleep 5
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
timeout 20 am force-stop $P; echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo K440_DONE
