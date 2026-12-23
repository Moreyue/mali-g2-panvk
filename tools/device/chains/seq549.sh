#!/system/bin/sh
# Kirby with the clocks of a warm tablet: Eden's vsync at 120 Hz instead of 60 (speed_limit=200 moves only that; the game's clock stays, and Kirby keeps itself
# at 60 by its clock). A frame that misses a tick then waits 8 ms for the next one and not 17, and the driver's pacing can hide it. Against the settings as they are.
# usage: [WAIT=<file in sgtotk>:<marker>] [MIN=3] [SPEED=200] [ORDER="f b f b"] [MORE="cfg.key=value ..."] sh seq549.sh <label>     f: with it, b: as it is,
# m: with it and MORE. Results in sgtotk/<label>.txt
R=/data/local/tmp/mali-g2; cd $R; L=${1:?label}; n=0; : > sgtotk/$L.txt
[ -n "$WAIT" ] && while ! grep -q ${WAIT#*:} sgtotk/${WAIT%%:*} 2> /dev/null; do sleep 5; done
for o in ${ORDER:-f b f b}; do n=$((n + 1)); s=; [ $o = b ] || s="cfg.speed_limit=${SPEED:-200}"; [ $o != m ] || s="$s $MORE"
  CAP=1968000 CAP8=2044800 sh ecfg.sh -- sh klong.sh $L-$n$o ${MIN:-3} $s >> sgtotk/$L.txt 2>&1; sleep 20; done
echo SEQ549_DONE >> sgtotk/$L.txt
