#!/system/bin/sh
# Kirby diagnostics runs (kdiag2.sh, system governor) that show when the GPU has nothing to do and what it waits for: the last
# three gapstat, latstat, submitstat and acqstat lines of each setting. Needs exp336 or later.
# usage: [WAIT=<file in sgtotk>:<marker>] sh kgap.sh <tag> <its package> <label> <setting> [<setting>...]
#   a setting is prop=value[,prop=value...] under debug.mesa.panvk., or - for none
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; cd $R; t=$1; pkg=$2; L=$3; [ -n "$4" ] || { echo usage; exit 2; }; shift 3
[ -n "$WAIT" ] && while ! grep -q ${WAIT#*:} sgtotk/${WAIT%%:*} 2> /dev/null; do sleep 10; done
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid $P > /dev/null; then echo busy; echo KGAP_DONE; exit 3; fi
trap 'timeout 20 am force-stop $P; for p in $(getprop | grep -o "debug\.mesa\.[a-z0-9.]*" | sort -u); do setprop $p ""; done; echo KGAP_DONE' EXIT; trap 'exit 4' INT TERM HUP
timeout 20 am force-stop $P; sleep 2; sh edeninst.sh eden/$t.zip $pkg | grep -E '^[0-9a-f]{32}'
n=0; for s in "$@"; do n=$((n + 1)); [ "$s" = - ] && s=
  sh kdiag2.sh $L-$n $(echo $s | tr , ' ') | grep -E '####|averageFPS|clock|faults'
  for k in gapstat latstat submitstat acqstat; do grep -h " $k " sgtotk/krun/$L-$n-ev.log | tail -3 | cut -d' ' -f5- | cut -c1-330; done
  sleep 15; done
