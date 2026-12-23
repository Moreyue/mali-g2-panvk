#!/system/bin/sh
# seq531: recording on the driver's thread in TOTK: off, always, automatic (no frame cap, system governor), two rounds.
# usage: [WAIT=<script>] sh seq531.sh <tag>
R=/data/local/tmp/mali-g2; O=$R/sgtotk/seq531.txt; cd $R; t=$1
[ -n "$WAIT" ] && while ps -A -o ARGS | grep -qE "^sh $WAIT"; do sleep 10; done; unset WAIT
: > $O; timeout 20 am force-stop com.miHoYo.Yuanshen.nightly; sleep 3
sh chain386.sh "$t:0 $t:2 $t:8" base 2 >> $O 2>&1
echo SEQ531_DONE >> $O
