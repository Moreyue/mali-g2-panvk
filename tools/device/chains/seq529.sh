#!/system/bin/sh
# Frames shown evenly (PANVK_G2_PACE=60) at the clock limits of a warm tablet: with Eden's asynchronous presentation A B B A,
# then without it. Kirby walking and standing, 2 minutes each.
# usage: [WAIT=file:marker] [ORDER='a1 b1 ...'] sh seq529.sh <tag> [cfg.key=value | prop=value ...]     results: sgtotk/seq529.txt, sgtotk/long529*.txt
# a: as it is, b: spaced; c: spaced, d: as it is, both without asynchronous presentation; w: as a, only watched by the pacing code;
# v: the window asks for 60 Hz; f: the same and FIFO; i: spaced with spare images
R=/data/local/tmp/mali-g2; cd $R; O=sgtotk/seq529.txt; : > $O; P=com.miHoYo.Yuanshen.nightly
if [ -n "$WAIT" ]; then while ! grep -q "${WAIT#*:}" ${WAIT%%:*} 2>/dev/null; do sleep 5; done; unset WAIT; fi
t=$1; shift; timeout 20 am force-stop $P; sh edeninst.sh eden/$t.zip $t | grep -E '^[0-9a-f]{32}' >> $O
run() { l=long529$1; shift; w=0; while [ $(sh touched.sh) -lt 60 ] && [ $w -lt 20 ]; do w=$((w + 1)); sleep 20; done; sleep 15
  CAP=1968000 CAP8=2044800 sh ecfg.sh -- sh klong.sh $l 2 cfg.use_asynchronous_gpu_emulation=true "$@" > sgtotk/$l.txt 2>&1
  echo "$(date +%T) $l $*" >> $O; grep -E '^(min|dmesg|pace|touched|Eden)' sgtotk/$l.txt >> $O; }
for x in ${ORDER:-b1 a1 b2 c1 d1 c2}; do case $x in
  a*) run $x cfg.async_presentation=true "$@";; b*) run $x cfg.async_presentation=true g2.pace=60 "$@";; c*) run $x g2.pace=60 "$@";;
  w*) run $x cfg.async_presentation=true g2.pace=60 g2.pace.mode=0 "$@";; v*) run $x cfg.async_presentation=true g2.pace=60 g2.pace.mode=2 "$@";;
  f*) run $x cfg.async_presentation=true g2.pace=60 g2.pace.mode=6 "$@";; i*) run $x cfg.async_presentation=true g2.pace=60 g2.pace.mode=9 "$@";; d*) run $x "$@";; esac; done
echo SEQ529_DONE >> $O
