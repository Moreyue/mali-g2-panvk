#!/system/bin/sh
# Kirby with the event wait fix: why passes that sample their own attachments end jobs, then ten minutes on the system
# governor about the start of the stage and eight on through it.
# usage: [WAIT=file:marker] T=exp380 sh seq511.sh; needs drv/$T and $T.zip in eden/ or the Syncthing directory.
R=/data/local/tmp/mali-g2; cd $R; T=${T:-exp380}; Q=cfg.use_asynchronous_gpu_emulation=true; O=sgtotk/seq511.txt; : > $O
[ -z "$WAIT" ] || until grep -q "${WAIT#*:}" "${WAIT%%:*}" 2> /dev/null; do sleep 5; done
[ -s eden/$T.zip ] || cp /storage/emulated/0/mali-g2-sync/drv/$T.zip eden/$T.zip
[ -s drv/$T/libvulkan_panfrost.so ] && [ -s eden/$T.zip ] || { echo "no $T" >> $O; echo SEQ511_DONE >> $O; exit 2; }
say() { echo "$(date +%T) $*" >> $O; }
timeout 20 am force-stop com.miHoYo.Yuanshen.nightly; sh edeninst.sh eden/$T.zip $T | grep -E '^[0-9a-f]{32}' >> $O
for i in a b; do # a: fills the shader cache
  PIN=1 sh kdiag2.sh d511$i $Q g2.pass.prof=1 g2.trace.after.s=88 > sgtotk/d511$i.txt 2>&1; say "d511$i $(grep -m1 averageFPS sgtotk/d511$i.txt) selfread $(grep -c selfread sgtotk/krun/d511$i-ev.log)"
done
sh klong.sh long511 10 $Q > sgtotk/long511.txt 2>&1; say "long511 $(grep -c '^min' sgtotk/long511.txt) minutes"
ROUTE=1 sh klong.sh route511 8 $Q > sgtotk/route511.txt 2>&1; say "route511 $(grep -c '^min' sgtotk/route511.txt) minutes"
echo SEQ511_DONE >> $O
