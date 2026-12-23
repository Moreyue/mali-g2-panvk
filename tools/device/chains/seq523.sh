#!/system/bin/sh
# CPU of the recording thread at the clock limit the system sets after a few minutes (cpu4-7 at 1968 MHz), standing, two builds in turn,
# then call stacks of the last one.
# usage: sh seq523.sh <tag> <tag>     results: sgtotk/seq523.txt (share of one core per thread), sgtotk/krun/cp523s-*-calls.txt.gz
R=/data/local/tmp/mali-g2; cd $R; O=sgtotk/seq523.txt; : > $O; A=$1; B=$2; P=com.miHoYo.Yuanshen.nightly
one() { timeout 20 am force-stop $P; sh edeninst.sh eden/$2.zip $2 | grep -E '^[0-9a-f]{32}' >> $O
  CG=$3 CAP=1968000 sh ecfg.sh use_asynchronous_gpu_emulation=true -- sh kprof.sh $1 5 > sgtotk/$1.txt 2>&1
  echo "$(date +%T) $1 $2 $(head -5 sgtotk/krun/$1-threads.txt | cut -d' ' -f1,3- | tr '\n' ' ') $(grep -E 'averageFPS|clock' sgtotk/$1.txt | tr '\n' ' ')" >> $O; }
one cp523a $A; one cp523b $B; one cp523c $B; one cp523d $A; one cp523s $B 1
echo SEQ523_DONE >> $O
