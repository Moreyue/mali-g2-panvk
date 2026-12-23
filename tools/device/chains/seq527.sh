#!/system/bin/sh
# Kirby's PGO counts on a counting build, then: does Eden's asynchronous presentation help at the clock limits of a warm tablet?
# With it off the thread that emulates the GPU waits for all recording before it presents. Walking, 2 minutes each, A B B A.
# usage: [WAIT=file:marker] sh seq527.sh <counting tag> <tag>     results: sgtotk/seq527.txt, sgtotk/pgo/kirby-*.profraw, sgtotk/long527*.txt
R=/data/local/tmp/mali-g2; cd $R; O=sgtotk/seq527.txt; : > $O; P=com.miHoYo.Yuanshen.nightly
if [ -n "$WAIT" ]; then while ! grep -q "${WAIT#*:}" ${WAIT%%:*} 2>/dev/null; do sleep 5; done; unset WAIT; fi
inst() { timeout 20 am force-stop $P; sh edeninst.sh eden/$1.zip $1 | grep -E '^[0-9a-f]{32}' >> $O; }
calm() { w=0; while [ $(sh touched.sh) -lt 60 ] && [ $w -lt 20 ]; do w=$((w + 1)); sleep 20; done; }
inst $1; calm; rm -f sgtotk/pgo/kirby-*.profraw; sh kpgo.sh kirby > sgtotk/kpgo527.txt 2>&1
echo "$(date +%T) kpgo $(grep -E 'averageFPS|clock|touched|no game' sgtotk/kpgo527.txt | tr '\n' ' ') $(ls sgtotk/pgo | grep -c kirby-) files" >> $O
inst $2
run() { l=long527$1; shift; calm; sleep 15
  CAP=1968000 CAP8=2044800 sh ecfg.sh -- sh klong.sh $l 2 cfg.use_asynchronous_gpu_emulation=true "$@" > sgtotk/$l.txt 2>&1
  echo "$(date +%T) $l $* $(grep -E '^min' sgtotk/$l.txt | tr '\n' ' ')" >> $O; }
run a1; run b1 cfg.async_presentation=true; run b2 cfg.async_presentation=true; run a2
echo SEQ527_DONE >> $O
