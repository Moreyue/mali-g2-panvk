#!/system/bin/sh
# After k451: the CPU profile of Kirby's recording thread, the build before against the new one with PANVK_G2_PASS_MERGE 0
# and 1, twice, in turns; then TOTK in the world at two places by chain386, two rounds, the TOTK build before first and
# last in each. usage: sh seq461.sh <new tag> <its package> <old tag> <its package> <old tag for TOTK>  (run detached)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; cd $R; n=$1; np=$2; o=$3; op=$4; t=${5:?usage}
clear() { timeout 20 am force-stop $P; for p in $(getprop | grep -o "debug\.mesa\.[a-z0-9.]*" | sort -u); do setprop $p ""; done; }
trap 'clear; echo SEQ461_DONE' EXIT; trap 'exit 4' INT TERM HUP
while ! grep -q K451_DONE sgtotk/k451.txt 2> /dev/null; do sleep 10
  grep -q GATES_DONE sgtotk/gates.txt && ! grep -q '^wrong=0' sgtotk/gates.txt && { echo "gates failed"; exit 1; }; done
inst() { timeout 20 am force-stop $P; sleep 2; sh edeninst.sh eden/$1.zip $2 | grep -E '^[0-9a-f]{32}|driver_path' | tr '\n' ' '; echo; }
for r in a b; do
  inst $o $op; sh kprof.sh seq461-o$r 3; sleep 20
  inst $n $np; sh kprof.sh seq461-n0$r 3 g2.pass.merge=0; sleep 20
  sh kprof.sh seq461-n1$r 3 g2.pass.merge=1; sleep 20
done
clear; sleep 60; [ $(sh touched.sh) -ge 60 ] || { echo touched; exit 4; }
sh chain386.sh "$t:2 $n:2:g2.pass.merge=0 $n:2:g2.pass.merge=1 $t:2" "base kakariko" 2 -
