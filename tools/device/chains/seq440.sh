#!/system/bin/sh
# seq440 (replaces seq437 and seq439): after seq434, the new dvs cases of vulkan_vtdep on exp316 at the default and at
# vt.track 226 (-> c440.txt: does a copy overtake the varying shading of a draw?), then, once exp319 is on the tablet,
# chain434 on exp319 (-> c441.txt) and only when it is clean k440 (Kirby exp316 against exp319), chain442 (TOTK exp314
# against exp319) and k439 (Kirby exp317 with the GPU pinned).
# usage: nohup sh seq440.sh > sgtotk/seq440.txt 2>&1 &
R=/data/local/tmp/mali-g2; cd $R
while pgrep -f '^sh (seq434|chain436|chain386|k438)' > /dev/null; do sleep 30; done
grep -q SEQ434_DONE sgtotk/seq434.txt || { echo "seq434 did not finish"; echo SEQ440_DONE; exit 2; }
timeout 20 am force-stop com.miHoYo.Yuanshen.nightly; sleep 3
sh chain390.sh exp316 "def 226" > sgtotk/c440.txt 2>&1; grep -E 'alone|at once|dmesg' sgtotk/c440.txt | cut -c1-300
w=0; while [ ! -f drv/exp319/ready ] && [ $w -lt 240 ]; do sleep 30; w=$((w + 1)); done
[ -f drv/exp319/ready ] || { echo "no exp319"; echo SEQ440_DONE; exit 6; }
sh chain434.sh exp319 > sgtotk/c441.txt 2>&1; tail -4 sgtotk/c441.txt
bad=$(grep -E '^def' sgtotk/c441.txt | grep -c 'bad=[1-9]')
if [ $bad != 0 ] || ! grep '^dmesg' sgtotk/c441.txt | tail -1 | grep -q '^dmesg 0$' ||
   ! grep -q '^regress: 36 pass, 0 fail' sgtotk/c441.txt; then
  echo "chain434 on exp319 not clean ($bad), no game runs"; echo SEQ440_DONE; exit 5; fi
sh k440.sh > sgtotk/k440.txt 2>&1; tail -3 sgtotk/k440.txt
sh chain442.sh > sgtotk/c442.txt 2>&1; tail -12 sgtotk/c442.txt
sh k439.sh > sgtotk/k439.txt 2>&1; tail -3 sgtotk/k439.txt; echo SEQ440_DONE
