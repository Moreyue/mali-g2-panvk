# Kirby diagnostics run from the save: trace file in Eden's external dir, Continue, stand 40 s, copy the trace.
# The FAU promotion lines of the shaders compiled while loading go to <label>-load.log.
# usage: sh kdiag2.sh <label> [prop=value...] (props under debug.mesa.panvk.)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; F=/storage/emulated/0/Android/data/$P/files; C=$R/sgtotk/krun; mkdir -p $C; cd $R
[ $(sh touched.sh) -ge 60 ] || { echo touched; exit 4; }
l=$1; shift
timeout 20 am force-stop $P; sleep 2
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
L=$F/g2ev.log; rm -f $L; touch $L; chown $(stat -c %u:%g $F) $L; chmod 660 $L; chcon $(ls -Z $F/config/config.ini | cut -d' ' -f1) $L
setprop debug.mesa.panvk.g2.diagnostics 1; setprop debug.mesa.panvk.g2.trace.file $L; setprop debug.mesa.panvk.g2.trace.after.s 100000
for kv in "$@"; do setprop debug.mesa.panvk.${kv%%=*} ${kv#*=}; done
echo "#### $l $(date +%T) props: $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"
sh edenrun.sh $l kirby-forgotten-land.nsp 45 | tail -1
sh edenpad.sh A wait:25 > /dev/null
grep -E 'ubopush|bdapush|image ' $L > $C/$l-load.log; : > $L
sh edenplay.sh $l-still wait:30 | grep -E 'averageFPS|clock|faults'
cp $L $C/$l-ev.log; : > $L
grep -E 'recstat (waitwhy|vttrack|cftrack|merge)|irdstat|bufwstat' $C/$l-ev.log | tail -12 | cut -c1-900
