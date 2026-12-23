#!/system/bin/sh
# Compressed colour targets with storage use (g2.afbc.storage) on the clocks of a warm tablet: rate, late frames, power; Kirby
# walking and standing (klong.sh), 3 minutes each, in the order given: 0 = off, 1 = price only, 3 = the real thing (needs
# g2.record.thread=0). usage: ORDER="0 1 3 0" sh seq568.sh > sgtotk/seq568.txt
R=/data/local/tmp/mali-g2; cd $R; i=0
for m in ${ORDER:-0 1 3 0}; do i=$((i + 1)); a=; [ $m = 0 ] || a=g2.afbc.storage=$m; [ $m != 3 ] || a="$a g2.record.thread=0"
  CAP=1804800 CAP8=1497600 sh ecfg.sh -- sh klong.sh s568-$i-$m ${MIN:-3} $a || break; sleep 5; done
echo SEQ568_DONE
