#!/system/bin/sh
# The part of seq516.sh that never ran: the vertex queue defaults at a low clock, exp383 against exp382 and against both off.
# usage: [WAIT=file:marker] T=exp383 OLD=exp382 sh seq518.sh
R=/data/local/tmp/mali-g2; cd $R; T=${T:-exp383}; OLD=${OLD:-exp382}; Q=cfg.use_asynchronous_gpu_emulation=true; O=sgtotk/seq518.txt; : > $O
[ -z "$WAIT" ] || until grep -q "${WAIT#*:}" "${WAIT%%:*}" 2> /dev/null; do sleep 5; done; unset WAIT # kb.sh reads it too
HZ=854400000 ROUNDS=2 sh kb.sh k516 $OLD:$Q $T:$Q $OLD:$Q,g2.vt.async=0,g2.inv.lazy=0 > sgtotk/k516.txt 2>&1; echo "$(date +%T) k516 $(tail -1 sgtotk/k516.txt)" >> $O
echo SEQ518_DONE >> $O
