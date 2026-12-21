#!/system/bin/sh
# Kirby on exp317 (exp316 plus the measurement-only PANVK_G2_PRICE_ATT): what loading and writing back attachments costs
# per pass. 17: colour LOAD treated as DONT_CARE on passes with 4+ colour targets (the G-buffer passes); 21: those also
# not written back; 15: no attachment loaded or written back on any pass (upper bound of pass merging). Images come out
# wrong with the knob; fps and the GPU counters are what count. Two rounds.
# usage: sh k438.sh  (run detached; leaves exp317 in Eden's slot, Eden stopped, no debug props)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid $P > /dev/null; then echo busy; echo K438_DONE; exit 3; fi
[ -d $R/eden-before/gpu_driver ] || { echo "no eden-before"; echo K438_DONE; exit 2; }
run() { [ $(sh touched.sh) -ge 60 ] || { echo touched; echo K438_DONE; exit 4; }; sh krun.sh "$@"; sleep 20; }
sh edeninst.sh eden/exp317.zip panvk-mali-g2-exp317-0aaf473-61b2c453 | grep -E '^[0-9a-f]{32}|driver_path' | tr '\n' ' '; echo
for r in a b; do
  run k438-def$r; run k438-p17$r g2.price.att=17; run k438-p21$r g2.price.att=21; run k438-p15$r g2.price.att=15
done
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
timeout 20 am force-stop $P; echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo K438_DONE
