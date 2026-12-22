#!/system/bin/sh
# After k451: the gates for a build that only changes how the ranges of PANVK_G2_VT_TRACK are kept, then the CPU profile of
# Kirby's recording thread on the build before and on this one, twice, in turns, and the frame rate of each.
# usage: sh seq456.sh <new tag> <its package> <old tag> <its package>  (run detached; leaves the new one in Eden's slot)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; cd $R; n=$1; np=$2; o=$3; op=${4:?usage}
trap 'timeout 20 am force-stop $P; for p in $(getprop | grep -o "debug\.mesa\.[a-z0-9.]*" | sort -u); do setprop $p ""; done; echo SEQ456_DONE' EXIT
trap 'exit 4' INT TERM HUP
while ! grep -q K451_DONE sgtotk/k451.txt 2> /dev/null; do sleep 10; done
REGRESS=0 sh gates.sh $n > sgtotk/gates.txt 2>&1; grep -E 'wrong=|dmesg|regress' sgtotk/gates.txt
grep -q '^wrong=0' sgtotk/gates.txt && grep -q '^dmesg 0' sgtotk/gates.txt || exit 1
inst() { timeout 20 am force-stop $P; sleep 2; sh edeninst.sh eden/$1.zip $2 | grep -E '^[0-9a-f]{32}|driver_path' | tr '\n' ' '; echo; }
for r in a b; do
  inst $o $op; sh kprof.sh seq456-o$r 3; sleep 20
  inst $n $np; sh kprof.sh seq456-n$r 3; sleep 20
done
