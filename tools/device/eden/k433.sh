#!/system/bin/sh
# Kirby, same session: exp310 against exp311 (events leave the deferred waits of the subqueues outside their source scope
# alone), ABBA at the default and at vt.track 2274, then one diagnostic run on exp311 (ev_src/ev_dst, cunk tags, vtf bld).
# usage: sh k433.sh  (run detached; leaves exp311 in Eden's slot, Eden stopped, no debug props)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid $P > /dev/null; then echo busy; echo K433_DONE; exit 3; fi
[ -d $R/eden-before/gpu_driver ] || { echo "no eden-before"; echo K433_DONE; exit 2; }
inst() { sh edeninst.sh eden/$1.zip $2 | grep -E '^[0-9a-f]{32}|driver_path' | tr '\n' ' '; echo; }
run() { [ $(sh touched.sh) -ge 60 ] || { echo touched; echo K433_DONE; exit 4; }; sh krun.sh "$@"; sleep 20; }
i310() { inst exp310 panvk-mali-g2-exp310-5a1499c-cfbd34fa; }
i311() { inst exp311 panvk-mali-g2-exp311-eed6fc9-8c0cba21; }
i310; run k433-310a; i311; run k433-311a; run k433-311b; i310; run k433-310b
run k433-310-2274a g2.vt.track=2274; i311; run k433-311-2274a g2.vt.track=2274; run k433-311-2274b g2.vt.track=2274
i310; run k433-310-2274b g2.vt.track=2274
i311; sh kdiag2.sh k433-311d; sleep 5
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
timeout 20 am force-stop $P; echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo K433_DONE
