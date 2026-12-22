#!/system/bin/sh
# After seq456: TOTK in the world at two places, the build before (exp323) against the new one with PANVK_G2_PASS_MERGE 0
# and 1, by chain386, two rounds, the old one first and last in each. The new one is $2 if seq456 found its gates clean,
# else $3. usage: sh seq457.sh <old tag> <new tag> <new tag to fall back to>  (run detached)
R=/data/local/tmp/mali-g2; cd $R; o=$1; n=$2; f=${3:?usage}
while ! grep -q SEQ456_DONE sgtotk/seq456.txt 2> /dev/null; do sleep 10; done
grep -q '^wrong=0' sgtotk/gates.txt && grep -q '^dmesg 0' sgtotk/gates.txt || n=$f
sleep 60; [ $(sh touched.sh) -ge 60 ] || { echo touched; echo SEQ457_DONE; exit 4; }
echo "old $o new $n"
sh chain386.sh "$o:2 $n:2:g2.pass.merge=0 $n:2:g2.pass.merge=1 $o:2" "base kakariko" 2 -
echo SEQ457_DONE
