#!/system/bin/sh
# Random synchronization programs on a new build (fzn.sh), and only when every mode is clean, the CPU comparison of seq523.sh with the one before.
# usage: sh seq524.sh <new tag> <old tag> [first seed] [programs a mode]     results: sgtotk/seq524.txt, sgtotk/fz/<new tag>.txt, sgtotk/seq523.txt
R=/data/local/tmp/mali-g2; cd $R; O=sgtotk/seq524.txt; : > $O; F=sgtotk/fz/$1.txt
timeout 20 am force-stop com.miHoYo.Yuanshen.nightly; timeout 20 am force-stop com.totkrecompandroid; dmesg -c > /dev/null
T=$1 S=${3:-9100000} N=${4:-500} sh fzn.sh > /dev/null 2>&1
awk '/^####/ {if (m) print m ": no result"; m=$0} /^SYNCFUZZ_RESULT/ {print m ": " $0; m=""} END {if (m) print m ": no result"}' $F >> $O
echo "$(date +%T) dmesg $(dmesg | grep -ciE 'mali.*(fault|error|reset|hang)')" >> $O
bad=$(grep '^####' $O | grep -v '^#### control' | grep -vc ' bad=0$'); echo "modes $(grep -c '^####' $O), wrong: $bad" >> $O
[ "$bad" = 0 ] && sh seq523.sh $2 $1 && cat sgtotk/seq523.txt >> $O
echo SEQ524_DONE >> $O
