#!/system/bin/sh
# Kirby, same session: exp316 against exp320 (exp318: with VT_TRACK bit 11 a buffer copy no longer goes ahead of
# fragment work into what the vertex shaders of its draws read, or their vertex and index buffers: v15 shades varyings
# when the fragment subqueue gets to a draw; exp319: pass-merge counts, diagnostics only; exp320: PANVK_G2_IDVS_EARLY,
# varyings shaded with positions, so the copies need not avoid that memory) and, with "early", exp320 with
# g2.idvs.early=1. Two rounds, one diagnostic run on each (cftrack: copies that skip the fragment wait, and why the
# others wait; merge: passes that could go on with the one before, and why not), then a CPU profile on exp320
# (kprof.sh; the unstripped library is /root/syms/exp320.so in WSL).
# usage: sh k440.sh [early]  (run detached; leaves exp320 in Eden's slot, Eden stopped, no debug props)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid $P > /dev/null; then echo busy; echo K440_DONE; exit 3; fi
[ -d $R/eden-before/gpu_driver ] || { echo "no eden-before"; echo K440_DONE; exit 2; }
inst() { sh edeninst.sh eden/$1.zip $2 | grep -E '^[0-9a-f]{32}|driver_path' | tr '\n' ' '; echo; }
run() { [ $(sh touched.sh) -ge 60 ] || { echo touched; echo K440_DONE; exit 4; }; sh krun.sh "$@"; sleep 20; }
i316() { inst exp316 panvk-mali-g2-exp316-0fce9d7-b253d3ed; }
i320() { inst exp320 panvk-mali-g2-exp320-0208797-4ab133ea; }
early() { [ "$1" = early ] && run "$2" g2.idvs.early=1; }
for r in a b; do
  i316; run k440-316$r; i320; run k440-320$r; early "$1" k440-e320$r
  early "$1" k440-e320${r}2; run k440-320${r}2; i316; run k440-316${r}2
done
sh kdiag2.sh k440-d316; sleep 5; i320; sh kdiag2.sh k440-d320; sleep 5
[ "$1" = early ] && { sh kdiag2.sh k440-de320 g2.idvs.early=1; sleep 5; }
sh kprof.sh k440-prof 3; sleep 5
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
timeout 20 am force-stop $P; echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo K440_DONE
