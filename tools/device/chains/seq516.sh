#!/system/bin/sh
# After seq515.sh: is a late frame on the system governor one too heavy for the clock or one that comes late from the CPU
# (g2.pass.prof, walking; tools/analysis/pprof_frames.py), and what listing up to 32 textures of a shader gives (exp383).
# usage: [WAIT=file:marker] T=exp383 OLD=exp382 sh seq516.sh
R=/data/local/tmp/mali-g2; cd $R; T=${T:-exp383}; OLD=${OLD:-exp382}; Q=cfg.use_asynchronous_gpu_emulation=true; O=sgtotk/seq516.txt; : > $O
[ -z "$WAIT" ] || until grep -q "${WAIT#*:}" "${WAIT%%:*}" 2> /dev/null; do sleep 5; done; unset WAIT # kb.sh reads it too
for t in $T $OLD; do [ -s drv/$t/libvulkan_panfrost.so ] && [ -s eden/$t.zip ] || { echo "no $t" >> $O; echo SEQ516_DONE >> $O; exit 2; }; done
say() { echo "$(date +%T) $*" >> $O; }
timeout 20 am force-stop com.miHoYo.Yuanshen.nightly; sh edeninst.sh eden/$T.zip $T | grep -E '^[0-9a-f]{32}' >> $O
W="stick:0:-1:3 stick:1:0:3 stick:0:1:3 stick:-1:0:3 rstick:1:0:4 rstick:-1:0:4 stick:0:-1:3 stick:1:0:3 stick:0:1:3 stick:-1:0:3"
STEPS="$W" sh kdiag2.sh d516g $Q g2.pass.prof=1 > sgtotk/d516g.txt 2>&1; say "d516g $(grep -m1 averageFPS sgtotk/d516g.txt)"
STEPS="$W" PIN=1 sh kdiag2.sh d516p $Q g2.pass.prof=1 > sgtotk/d516p.txt 2>&1; say "d516p $(grep -m1 averageFPS sgtotk/d516p.txt)"
HZ=854400000 ROUNDS=2 sh kb.sh k516 $OLD:$Q $T:$Q $OLD:$Q,g2.vt.async=0,g2.inv.lazy=0 > sgtotk/k516.txt 2>&1; say "k516 $(tail -1 sgtotk/k516.txt)"
echo SEQ516_DONE >> $O
