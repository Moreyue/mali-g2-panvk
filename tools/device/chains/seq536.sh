#!/system/bin/sh
# Kirby for ten minutes at a time under the system governor from a cool tablet, Eden's asynchronous GPU emulation and presentation on:
# frames shown evenly (b) against as they come (a). What the default of PANVK_G2_PACE is decided on, and whether 60 is held.
# usage: [ORDER='b1 a1 a2 b2'] [MIN=10] sh seq536.sh <tag>      results: sgtotk/seq536.txt, sgtotk/long536*.txt (klongsum.py)
R=/data/local/tmp/mali-g2; cd $R; O=sgtotk/seq536.txt; : > $O; t=$1
timeout 20 am force-stop com.miHoYo.Yuanshen.nightly; sh edeninst.sh eden/$t.zip $t | grep -E '^[0-9a-f]{32}' >> $O
for x in ${ORDER:-b1 a1 a2 b2}; do w=0; while [ $(sh touched.sh) -lt 60 ] && [ $w -lt 20 ]; do w=$((w + 1)); sleep 20; done
  sleep 240; p=0; case $x in b*) p=1;; esac # the same rest before every run
  sh klong.sh long536$x ${MIN:-10} cfg.use_asynchronous_gpu_emulation=true cfg.async_presentation=true g2.pace=$p > sgtotk/long536$x.txt 2>&1
  echo "$(date +%T) long536$x pace=$p" >> $O; grep -E '^(min|dmesg|pace|touched|Eden)' sgtotk/long536$x.txt >> $O; done
echo SEQ536_DONE >> $O
