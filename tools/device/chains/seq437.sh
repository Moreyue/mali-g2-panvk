#!/system/bin/sh
# seq437: after seq434 (which runs k438 now), chain434 on exp316 (synthetic, -> c437.txt) and, only when it is clean, k437 (Kirby exp314 against exp316), then
# chain438 (TOTK exp314 against exp316).
# usage: nohup sh seq437.sh > sgtotk/seq437.txt 2>&1 &
R=/data/local/tmp/mali-g2; cd $R
while pgrep -f '^sh (seq433|seq434|seq435|chain433|chain434|chain436|k433|k434|k435)' > /dev/null; do sleep 30; done
grep -q SEQ434_DONE sgtotk/seq434.txt || { echo "seq434 did not finish"; echo SEQ437_DONE; exit 2; }
timeout 20 am force-stop com.miHoYo.Yuanshen.nightly; sleep 3
sh chain434.sh exp316 > sgtotk/c437.txt 2>&1; tail -4 sgtotk/c437.txt
bad=$(grep -E '^def' sgtotk/c437.txt | grep -c 'bad=[1-9]')
if [ $bad != 0 ] || ! grep '^dmesg' sgtotk/c437.txt | tail -1 | grep -q '^dmesg 0$' ||
   ! grep -q '^regress: 36 pass, 0 fail' sgtotk/c437.txt; then
  echo "chain434 on exp316 not clean ($bad), no game runs"; echo SEQ437_DONE; exit 5; fi
sh k437.sh > sgtotk/k437.txt 2>&1; tail -3 sgtotk/k437.txt
sh chain438.sh > sgtotk/c438.txt 2>&1; tail -12 sgtotk/c438.txt; echo SEQ437_DONE
