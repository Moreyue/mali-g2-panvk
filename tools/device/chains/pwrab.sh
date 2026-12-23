#!/system/bin/sh
# Rate, late frames, GPU clock and power of Kirby (klong.sh, walking and standing) with one group of settings after the other, on
# the CPU clocks of a warm tablet. Groups are arguments, the settings in one divided by commas, "-" for none; begin and end with
# the same one, a tablet gets warmer. usage: [MIN=3] sh pwrab.sh <name> g2.merge.mb=0 - g2.merge.mb=0     results: sgtotk/<name>.txt
R=/data/local/tmp/mali-g2; cd $R; l=$1; shift; O=sgtotk/$l.txt; : > $O; i=0
for g in "$@"; do i=$((i + 1)); [ "$g" = - ] && g=
  CAP=${CAP:-1804800} CAP8=${CAP8:-1497600} sh ecfg.sh -- sh klong.sh $l-$i ${MIN:-3} $(echo "$g" | tr , ' ') >> $O 2>&1 || break; sleep 5; done
echo PWRAB_DONE >> $O
