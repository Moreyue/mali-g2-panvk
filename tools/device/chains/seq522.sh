#!/system/bin/sh
# What late frames of Kirby wait for once the system has lowered the clock limit of cpu4-7 (held at 1968 MHz from the start), walking.
# usage: T=exp385 sh seq522.sh      analysis: tools/analysis/lateframes.py
R=/data/local/tmp/mali-g2; cd $R; T=${T:-exp385}; O=sgtotk/seq522.txt; : > $O
timeout 20 am force-stop com.miHoYo.Yuanshen.nightly; sh edeninst.sh eden/$T.zip $T | grep -E '^[0-9a-f]{32}' >> $O
W="stick:0:-1:3 stick:1:0:3 stick:0:1:3 stick:-1:0:3 rstick:1:0:4 rstick:-1:0:4 stick:0:-1:3 stick:1:0:3 stick:0:1:3 stick:-1:0:3"
CAP=1968000 SCHED=4 STEPS="$W" sh ecfg.sh -- sh kdiag2.sh d522w cfg.use_asynchronous_gpu_emulation=true g2.pass.prof=1 > sgtotk/d522w.txt 2>&1
echo "$(date +%T) d522w $(grep averageFPS sgtotk/d522w.txt | tr '\n' ' ')" >> $O
echo SEQ522_DONE >> $O
