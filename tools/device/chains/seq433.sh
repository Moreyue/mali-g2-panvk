#!/system/bin/sh
# seq433: after seq432, chain433 (exp311 synthetic) and, only when it is clean, k433 (Kirby exp310 against exp311).
# usage: nohup sh seq433.sh > sgtotk/seq433.txt 2>&1 &
R=/data/local/tmp/mali-g2; cd $R
while pgrep -f '^sh (seq431|seq432|chain428|k310)' > /dev/null; do sleep 30; done
grep -q SEQ432_DONE sgtotk/seq432.txt || { echo "seq432 did not finish"; echo SEQ433_DONE; exit 2; }
timeout 20 am force-stop com.miHoYo.Yuanshen.nightly; sleep 3
sh chain433.sh exp311 > sgtotk/c433.txt 2>&1; tail -4 sgtotk/c433.txt
bad=$(grep -E '^(def|2274)' sgtotk/c433.txt | grep -c 'bad=[1-9]')
if [ $bad != 0 ] || ! grep '^dmesg' sgtotk/c433.txt | tail -1 | grep -q '^dmesg 0$' ||
   ! grep -q '^regress: 36 pass, 0 fail' sgtotk/c433.txt; then
  echo "chain433 not clean ($bad), no Kirby run"; echo SEQ433_DONE; exit 5; fi
sh k433.sh > sgtotk/k433.txt 2>&1; tail -3 sgtotk/k433.txt; echo SEQ433_DONE
