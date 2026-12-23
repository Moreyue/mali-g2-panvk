#!/system/bin/sh
# What late frames of Kirby wait for at the clock limits of a warm tablet with Eden's asynchronous presentation on (seq522.sh was
# without), walking; x1 as it is, x2 with the frames shown evenly.
# usage: sh seq535.sh <tag>      results: sgtotk/seq535.txt, sgtotk/krun/d535*      analysis: tools/analysis/lateframes.py
R=/data/local/tmp/mali-g2; cd $R; O=sgtotk/seq535.txt; : > $O; t=$1
timeout 20 am force-stop com.miHoYo.Yuanshen.nightly; sh edeninst.sh eden/$t.zip $t | grep -E '^[0-9a-f]{32}' >> $O
W="stick:0:-1:3 stick:1:0:3 stick:0:1:3 stick:-1:0:3 rstick:1:0:4 rstick:-1:0:4 stick:0:-1:3 stick:1:0:3 stick:0:1:3 stick:-1:0:3"
for x in x1 x2; do w=0; while [ $(sh touched.sh) -lt 60 ] && [ $w -lt 20 ]; do w=$((w + 1)); sleep 20; done; sleep 10; p=0; [ $x = x2 ] && p=1
  CAP=1968000 CAP8=2044800 SCHED=8 STEPS="$W" sh ecfg.sh -- sh kdiag2.sh d535$x cfg.use_asynchronous_gpu_emulation=true cfg.async_presentation=true g2.pass.prof=1 g2.pace=$p > sgtotk/d535$x.txt 2>&1
  echo "$(date +%T) d535$x $(grep averageFPS sgtotk/d535$x.txt | tr '\n' ' ')" >> $O; done
echo SEQ535_DONE >> $O
