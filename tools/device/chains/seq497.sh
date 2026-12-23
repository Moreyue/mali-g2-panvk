#!/system/bin/sh
# Kirby at a stable 60 with Eden's asynchronous GPU: how much room the GPU has, which passes take its time, and ten minutes.
# Not run yet (the user had the tablet stopped on 2026-12-22). usage: T=exp377 sh seq497.sh; needs eden/$T.zip, drv/$T,
# and the versions of kb.sh, kdiag2.sh, klong.sh in the repository.
R=/data/local/tmp/mali-g2; cd $R; T=${T:-exp377}; Q=cfg.use_asynchronous_gpu_emulation=true; O=sgtotk/seq497.txt; : > $O
[ -s drv/$T/libvulkan_panfrost.so ] && [ -s eden/$T.zip ] || { echo "no $T" >> $O; echo SEQ497_DONE >> $O; exit 2; }
say() { echo "$(date +%T) $*" >> $O; }
# Without the speed limit the rate is what the GPU can do, not the 60 of the game: pinned, so that settings compare.
U=$Q,cfg.use_speed_limit=false
ROUNDS=2 sh kb.sh k499 $T:$U $T:$U,g2.vt.async=13,g2.inv.lazy=3 $T:$U,g2.afbc.storage=2 > sgtotk/k499.txt 2>&1; say "k499 $(tail -1 sgtotk/k499.txt)"
PIN=1 sh kdiag2.sh d497 $Q g2.pass.prof=1 > sgtotk/d497.txt 2>&1; say "d497 pprof lines $(grep -c 'pprof [0-9]' sgtotk/krun/d497-ev.log)"
sh klong.sh long497 10 $Q > sgtotk/long497.txt 2>&1; say "long497 $(grep -c '^min' sgtotk/long497.txt) minutes"
T=$T S=4000000 N=1000 sh fzn.sh > /dev/null 2>&1; grep -E 'bad=|FZN' sgtotk/fz/$T.txt >> $O
echo SEQ497_DONE >> $O
