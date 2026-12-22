#!/system/bin/sh
# Acceptance of a build with default settings: gates.sh, then Kirby (system governor) and TOTK (system governor) against
# exp338, Metal Dogs twice per build at a low clock (Eden's 60 fps limit is on). Stops before any game if the gates find something wrong.
# usage: sh seq488.sh <tag> [old tag]    results: sgtotk/{seq488,gates-<tag>,k488,seq488t,md488}.txt, marker SEQ488_DONE
cd /data/local/tmp/mali-g2; T=${1:?tag}; OLD=${2:-exp338}; O=sgtotk/seq488.txt; P=com.miHoYo.Yuanshen.nightly; G=/sys/class/devfreq/gpufreq_core
echo "tag $T old $OLD" > $O
trap 'echo SEQ488_DONE >> $O' EXIT; trap 'exit 4' INT TERM HUP
for t in $T $OLD; do [ -s eden/$t.zip ] || cp /storage/emulated/0/mali-g2-sync/drv/$t.zip eden/ || { echo "no package of $t" >> $O; exit 2; }; done
clr() { for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done; }
clr; sh gates.sh $T > sgtotk/gates-$T.txt 2>&1
grep -q '^wrong=0$' sgtotk/gates-$T.txt && grep -q '^dmesg 0$' sgtotk/gates-$T.txt || { echo "gates failed" >> $O; exit 1; }
echo "gates good" >> $O; sleep 60
ROUNDS=3 GOV=1 sh kb.sh k488 $OLD $T > sgtotk/k488.txt 2>&1; echo "kirby done" >> $O; sleep 60
clr; sh chain386.sh "$OLD:2 $T:2" "base kakariko" 2 - > sgtotk/seq488t.txt 2>&1; echo "totk done" >> $O
sleep 60; timeout 20 am force-stop com.totkrecompandroid; clr
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq); : > sgtotk/md488.txt
for r in 1 2; do for t in $OLD $T; do
  w=0; while [ $(sh touched.sh) -lt 60 ]; do [ $w -ge 480 ] && { echo touched >> $O; exit 4; }; w=$((w + 1)); sleep 30; done
  m=$(sh edeninst.sh eden/$t.zip $t | grep -E '^[0-9a-f]{32}' | cut -c1-32)
  [ "$m" = "$(md5sum < drv/$t/libvulkan_panfrost.so | cut -c1-32)" ] || { echo "$t is not installed" >> $O; exit 6; }
  echo "== md488-$r $t" >> sgtotk/md488.txt; l=md488-$t-$r; sh edenrun.sh $l metal-dogs.nsp 35 | tail -1 >> sgtotk/md488.txt
  # to the first 3D scene, as in chain424.sh
  sh edenpad.sh A wait:4 A wait:4 A wait:25 A wait:2 A wait:2 hold:B:6 A wait:1 A wait:1 A wait:1 A wait:1 A wait:1 A wait:1 A wait:1 A wait:1 wait:4
  (sh pinfreq.sh ${MDHZ:-460800000} 45 > /dev/null 2>&1 &); sleep 5
  sh edenplay.sh $l-still wait:14 | grep -E 'averageFPS|clock|faults' >> sgtotk/md488.txt
  sh edenplay.sh $l-walk stick:1:0:3 stick:0:1:3 stick:-1:0:3 stick:0:-1:3 | grep -E 'averageFPS|clock|faults' >> sgtotk/md488.txt
  timeout 20 am force-stop $P; pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq; sleep 20
done; done
echo "metal dogs done" >> $O
