# Kirby A/B run on the installed driver: relaunch, Continue, measure. usage: sh krun.sh <label> [prop=value...] (props under debug.mesa.panvk.)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; C=$R/sgtotk/krun; mkdir -p $C; cd $R
[ $(sh touched.sh) -ge 60 ] || { echo touched; exit 4; }
l=$1; shift
timeout 20 am force-stop $P; sleep 2
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
for kv in "$@"; do setprop debug.mesa.panvk.${kv%%=*} ${kv#*=}; done
echo "#### $l $(date +%T) props: $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"
t=$(date '+%m-%d %H:%M:%S.000')
sh edenrun.sh $l kirby-forgotten-land.nsp 45 | tail -1
sh edenpad.sh A wait:25 > /dev/null
(sleep 3; for i in 1 2 3; do bin/counter_percore > $C/$l-cnt$i.json 2> /dev/null; done) & cp=$!
(for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22; do cat /sys/devices/system/cpu/cpufreq/policy*/scaling_cur_freq | tr '\n' ' '; echo; sleep 0.5; done > $C/$l-cpu.txt) & cf=$!
sh edenplay.sh $l-still wait:12 | grep -E 'averageFPS|clock|faults'; wait $cp $cf
awk '{for (i = 1; i <= NF; i++) s[i] += $i; n = NF} END {printf "cpu MHz"; for (i = 1; i <= n; i++) printf " %d", s[i] / NR / 1000; print ""}' $C/$l-cpu.txt
awk '/layerName/ {y = (/miHoYo|yuzu/ && /SurfaceView|BLAST/)} y && /present2present histogram/ {getline; printf "frames"; for (i = 1; i <= NF; i++) {split($i, a, "="); if (a[2] > 0) printf " %s", $i}; print ""; exit}' eden/$l-still-ts.txt
sh edenplay.sh $l-walk stick:0:-1:3 stick:1:0:3 stick:0:1:3 stick:-1:0:3 | grep -E 'averageFPS|clock' | head -2
cp eden/$l-still.png eden/$l-still-ts.txt eden/$l-walk-ts.txt $C/ 2>/dev/null
echo "log: $(logcat -d -T "$t" 2>/dev/null | grep -o -E "panvk g2: [a-z.]*=[0-9]*( \([a-z]*\))?" | sort | uniq -c | tr "\n" " ")"; logcat -d -T "$t" 2>/dev/null | grep -E "g2 carry|vttrack|panvk record" | sed "s/^.*MESA/MESA/" > $C/$l-g2.txt; tail -4 $C/$l-g2.txt | cut -c1-600
