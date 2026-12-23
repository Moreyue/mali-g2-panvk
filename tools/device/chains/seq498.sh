#!/system/bin/sh
# Kirby at a stable 60 with Eden's asynchronous GPU: which passes take the GPU's time, ten minutes, and how much room it has.
# usage: T=exp377 sh seq498.sh; needs eden/$T.zip and drv/$T.
R=/data/local/tmp/mali-g2; cd $R; T=${T:-exp377}; Q=cfg.use_asynchronous_gpu_emulation=true; O=sgtotk/seq498.txt; : > $O
[ -s drv/$T/libvulkan_panfrost.so ] && [ -s eden/$T.zip ] || { echo "no $T" >> $O; echo SEQ498_DONE >> $O; exit 2; }
say() { echo "$(date +%T) $*" >> $O; }
timeout 20 am force-stop com.miHoYo.Yuanshen.nightly; sh edeninst.sh eden/$T.zip $T | grep -E '^[0-9a-f]{32}' >> $O
PIN=1 sh kdiag2.sh d498 $Q g2.pass.prof=1 > sgtotk/d498.txt 2>&1; say "d498 pprof lines $(grep -c 'pprof [0-9]' sgtotk/krun/d498-ev.log) $(grep -m1 averageFPS sgtotk/d498.txt)"
sh klong.sh long498 10 $Q > sgtotk/long498.txt 2>&1; say "long498 $(grep -c '^min' sgtotk/long498.txt) minutes"
HZ=1248000000 ROUNDS=2 sh kb.sh k501 $T:$Q $T:$Q,g2.vt.async=13,g2.inv.lazy=3 $T:$Q,g2.afbc.storage=2 > sgtotk/k501.txt 2>&1; say "k501 $(tail -1 sgtotk/k501.txt)"
T=$T S=4000000 N=1000 sh fzn.sh > /dev/null 2>&1; grep -E 'bad=|FZN' sgtotk/fz/$T.txt >> $O
echo SEQ498_DONE >> $O
