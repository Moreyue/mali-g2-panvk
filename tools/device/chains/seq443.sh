#!/system/bin/sh
# exp323 (exp322 with g2_ranges_add in one pass): chain434 (vulkan_vtdep and the regress cases), and when that is clean one
# Kirby diagnostics run (cftrack over_w / skip against exp322's 1156 / 21992 per s) and one CPU profile. Leaves exp323 in
# Eden's slot, Eden stopped, no debug props.
R=/data/local/tmp/mali-g2; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then
  echo busy; echo SEQ443_DONE; exit 3
fi
sh chain434.sh exp323 > sgtotk/c444.txt 2>&1; tail -4 sgtotk/c444.txt
bad=$(grep -E '^def' sgtotk/c444.txt | grep -c 'bad=[1-9]')
if [ $bad != 0 ] || ! grep '^dmesg' sgtotk/c444.txt | tail -1 | grep -q '^dmesg 0$' ||
   ! grep -q '^regress: 36 pass, 0 fail' sgtotk/c444.txt; then
  echo "not clean ($bad), no game runs"; echo SEQ443_DONE; exit 5; fi
sh edeninst.sh eden/exp323.zip panvk-mali-g2-exp323-28824ba-dafc89c1 | grep -E '^[0-9a-f]{32}|driver_path' | tr '\n' ' '; echo
sh kdiag2.sh k443-d323
sh kprof.sh k443-p323 3
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
timeout 20 am force-stop com.miHoYo.Yuanshen.nightly
echo "dmesg $(dmesg | grep -i -c -E 'page fault|device lost|gpu reset|CS FATAL')"
echo SEQ443_DONE
