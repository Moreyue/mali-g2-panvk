#!/system/bin/sh
# seq434: after seq433, chain434 (exp314 synthetic) and, only when it is clean, k434 (Kirby on exp314) and k438 (Kirby
# on exp317, measurement-only pricing of attachment loads and stores), then chain436 (TOTK: one frame in flight against
# two, on exp314).
# usage: nohup sh seq434.sh > sgtotk/seq434.txt 2>&1 &
R=/data/local/tmp/mali-g2; cd $R
while pgrep -f '^sh (seq431|seq432|seq433|chain428|chain433|k433)' > /dev/null; do sleep 30; done
grep -q SEQ433_DONE sgtotk/seq433.txt || { echo "seq433 did not finish"; echo SEQ434_DONE; exit 2; }
timeout 20 am force-stop com.miHoYo.Yuanshen.nightly; sleep 3
sh chain434.sh exp314 > sgtotk/c434.txt 2>&1; tail -4 sgtotk/c434.txt
bad=$(grep -E '^def' sgtotk/c434.txt | grep -c 'bad=[1-9]')
if [ $bad != 0 ] || ! grep '^dmesg' sgtotk/c434.txt | tail -1 | grep -q '^dmesg 0$' ||
   ! grep -q '^regress: 36 pass, 0 fail' sgtotk/c434.txt; then
  echo "chain434 not clean ($bad), no Kirby run"; echo SEQ434_DONE; exit 5; fi
sh k434.sh > sgtotk/k434.txt 2>&1; tail -3 sgtotk/k434.txt
sh k438.sh > sgtotk/k438.txt 2>&1; tail -3 sgtotk/k438.txt
sh chain436.sh > sgtotk/c436.txt 2>&1; tail -12 sgtotk/c436.txt; echo SEQ434_DONE
