#!/system/bin/sh
# Counts for the driver build's profile (driver/android/pgo): Kirby, asynchronous GPU emulation on and off, and TOTK at three places.
# usage: sh seq521.sh [tag of the driver built with PGO=generate]     results: sgtotk/pgo/*.profraw, sgtotk/c385/*.profraw
cd /data/local/tmp/mali-g2; T=${1:-pgo386}; O=sgtotk/seq521.txt; : > $O; P=com.miHoYo.Yuanshen.nightly
timeout 20 am force-stop $P; sh edeninst.sh eden/$T.zip $T | grep -E '^[0-9a-f]{32}' >> $O
sh kpgo.sh kirby > sgtotk/kpgo.txt 2>&1; echo "$(date +%T) kirby: $(ls sgtotk/pgo | tr '\n' ' ')" >> $O
timeout 20 am force-stop $P; sleep 10; NOLOR=1 sh chain385.sh $T > sgtotk/c385.txt 2>&1; echo "$(date +%T) totk: $(ls sgtotk/c385/*.profraw | tr '\n' ' ')" >> $O
echo SEQ521_DONE >> $O
