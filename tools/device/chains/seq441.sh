#!/system/bin/sh
# After seq440: one Kirby diagnostics run on exp321 (exp320 plus the ubopush why= histogram: why the uniform buffer
# loads of Kirby's shaders never become FAU words). Leaves exp321 in Eden's slot, Eden stopped, no debug props.
R=/data/local/tmp/mali-g2; cd $R
until grep -q SEQ440_DONE sgtotk/seq440.txt; do sleep 60; done
sleep 30
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then
  echo busy; echo SEQ441_DONE; exit 3
fi
sh edeninst.sh eden/exp321.zip panvk-mali-g2-exp321-a40b02a-14acf3ed | grep -E '^[0-9a-f]{32}|driver_path' | tr '\n' ' '; echo
sh kdiag2.sh k441-d321
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
timeout 20 am force-stop com.miHoYo.Yuanshen.nightly
grep -o 'ubopush stage=[0-9].*' sgtotk/krun/k441-d321-load.log | sed 's/ base=[0-9]*//' | sort | uniq -c | sort -rn | head -20
echo SEQ441_DONE
