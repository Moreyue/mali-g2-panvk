#!/system/bin/sh
# Kirby, asynchronous GPU, exp379: what the needless wait at Eden's idle events cost (g2.event.lazy=13 is how it was from
# exp372 on), and what the waits at command buffer boundaries cost (g2.vt.track=2286 leaves them out: pricing only).
# At 1248 MHz the GPU alone sets the rate.
# usage: T=exp379 sh seq500.sh
R=/data/local/tmp/mali-g2; cd $R; T=${T:-exp379}; Q=cfg.use_asynchronous_gpu_emulation=true; O=sgtotk/seq500.txt; : > $O
cp /storage/emulated/0/mali-g2-sync/drv/$T.zip eden/$T.zip; [ -s drv/$T/libvulkan_panfrost.so ] && [ -s eden/$T.zip ] || { echo "no $T" >> $O; echo SEQ500_DONE >> $O; exit 2; }
say() { echo "$(date +%T) $*" >> $O; }
timeout 20 am force-stop com.miHoYo.Yuanshen.nightly; sh edeninst.sh eden/$T.zip $T | grep -E '^[0-9a-f]{32}' >> $O
PIN=1 sh kdiag2.sh d500 $Q g2.pass.prof=1 g2.trace.after.s=88 > sgtotk/d500.txt 2>&1; say "d500 $(grep -m1 averageFPS sgtotk/d500.txt)"
HZ=1248000000 ROUNDS=2 sh kb.sh k510 $T:$Q $T:$Q,g2.event.lazy=13 $T:$Q,g2.vt.track=2286 $T:$Q,g2.vt.async=13,g2.inv.lazy=3 > sgtotk/k510.txt 2>&1; say "k510 $(tail -1 sgtotk/k510.txt)"
echo SEQ500_DONE >> $O
