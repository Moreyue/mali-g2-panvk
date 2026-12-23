#!/system/bin/sh
# Kirby with the event wait fix and VT_ASYNC=13, INV_LAZY=3 as defaults (exp381): why passes that sample their own
# attachments end jobs, ten minutes on the system governor about the start of the stage, eight on through it, both
# settings against the old ones at a clock too low for 60 and with Eden's synchronous GPU, random programs.
# usage: [WAIT=file:marker] T=exp381 sh seq511.sh; needs drv/$T and $T.zip in eden/ or the mali-g2-sync directory.
R=/data/local/tmp/mali-g2; cd $R; T=${T:-exp381}; Q=cfg.use_asynchronous_gpu_emulation=true; O=sgtotk/seq511.txt; : > $O
OLD=g2.vt.async=0,g2.inv.lazy=0
[ -z "$WAIT" ] || until grep -q "${WAIT#*:}" "${WAIT%%:*}" 2> /dev/null; do sleep 5; done; unset WAIT # kb.sh reads it too
[ -s eden/$T.zip ] || cp /storage/emulated/0/mali-g2-sync/drv/$T.zip eden/$T.zip
[ -s drv/$T/libvulkan_panfrost.so ] && [ -s eden/$T.zip ] || { echo "no $T" >> $O; echo SEQ511_DONE >> $O; exit 2; }
say() { echo "$(date +%T) $*" >> $O; }
timeout 20 am force-stop com.miHoYo.Yuanshen.nightly; sh edeninst.sh eden/$T.zip $T | grep -E '^[0-9a-f]{32}' >> $O
for i in a b; do # a: fills the shader cache
  PIN=1 sh kdiag2.sh d511$i $Q g2.pass.prof=1 g2.trace.after.s=88 > sgtotk/d511$i.txt 2>&1; say "d511$i $(grep -m1 averageFPS sgtotk/d511$i.txt) selfread $(grep -c selfread sgtotk/krun/d511$i-ev.log)"
done
sh klong.sh long511 10 $Q > sgtotk/long511.txt 2>&1; say "long511 $(grep -c '^min' sgtotk/long511.txt) minutes"
ROUTE=1 sh klong.sh route511 8 $Q > sgtotk/route511.txt 2>&1; say "route511 $(grep -c '^min' sgtotk/route511.txt) minutes"
HZ=979200000 ROUNDS=2 sh kb.sh k511 $T:$Q,$OLD $T:$Q > sgtotk/k511.txt 2>&1; say "k511 $(tail -1 sgtotk/k511.txt)"
GOV=1 ROUNDS=2 sh kb.sh k512 $T:$OLD $T > sgtotk/k512.txt 2>&1; say "k512 $(tail -1 sgtotk/k512.txt)"
T=$T S=5000000 N=500 sh fzn.sh > /dev/null 2>&1; grep -E 'bad=|FZN' sgtotk/fz/$T.txt >> $O
echo SEQ511_DONE >> $O
