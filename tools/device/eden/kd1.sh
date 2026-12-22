#!/system/bin/sh
# One Kirby diagnostics run on a driver: installs eden/<tag>.zip, kdiag2.sh, then the recstat lines asked for.
# usage: sh kd1.sh <tag> <package> <label> [prop=value...] ; SHOW=<regex> (default passmerge|passhold|merge|per_s)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; cd $R; t=$1; pkg=$2; l=${3:?usage}; shift 3
trap 'timeout 20 am force-stop $P; for p in $(getprop | grep -o "debug\.mesa\.[a-z0-9.]*" | sort -u); do setprop $p ""; done; echo KD1_DONE' EXIT
timeout 20 am force-stop $P; sleep 2; sh edeninst.sh eden/$t.zip $pkg | grep -E '^[0-9a-f]{32}'
sh kdiag2.sh $l "$@" | grep -v recstat; grep -h -E "recstat (${SHOW:-passmerge|passhold|merge|per_s})" sgtotk/krun/$l-ev.log | tail -8 | cut -d' ' -f5- | cut -c1-700
