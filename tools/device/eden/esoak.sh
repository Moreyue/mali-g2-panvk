#!/system/bin/sh
# Does a game keep running in Eden? Repeats some pad steps for minutes; per minute the rate, clocks and faults, at the end the crash
# records. The game's save is put back afterwards. On the installed driver, system governor.
# usage: sh esoak.sh <label> <rom> <title id> <minutes> "<steps after loading>" "<steps repeated>" [prop=value... | cfg.<key>=<value>...]
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; F=/storage/emulated/0/Android/data/$P/files; C=$R/sgtotk/krun; cd $R
G=/sys/class/devfreq/gpufreq_core; CF=$F/config/config.ini; KEEP=eden/config.kb; keys=; l=$1; rom=$2; id=$3; min=$4; first=$5; loop=$6; shift 6
[ -s $KEEP ] && { echo "$KEEP is there: a run was killed, look first"; exit 2; }
sv=$(ls -d $F/nand/user/save/0000000000000000/*/$id 2> /dev/null | head -1); [ -d eden/save.$id ] && { echo "eden/save.$id is there: a run was killed, look first"; exit 2; }
T0=$(cut -d. -f1 /proc/uptime); t0=$(date '+%m-%d %H:%M:%S.000')
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence|qi_utils' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
timeout 20 am force-stop $P; sleep 2; cp $CF $KEEP; [ -n "$sv" ] && cp -rp $sv eden/save.$id
line() { sed -e "s|^$1\\\\default=.*|$1\\\\default=$2|" -e "s|^$1=.*|$1=$3|" $CF > eden/cfg.kb; [ -s eden/cfg.kb ] && cat eden/cfg.kb > $CF; rm -f eden/cfg.kb; }
fin() { timeout 20 am force-stop $P; sleep 1; for k in $keys; do line $k "$(grep "^$k.default=" $KEEP | cut -d= -f2)" "$(grep "^$k=" $KEEP | cut -d= -f2)"; done
  cmp $KEEP $CF && rm -f $KEEP; for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
  if [ -n "$sv" ]; then for f in $(ls eden/save.$id); do cat eden/save.$id/$f > $sv/$f; done; diff -r eden/save.$id $sv && rm -rf eden/save.$id; fi
  logcat -b crash -d -T "$t0" | grep -E 'signal|backtrace|#0[0-9] ' | head -40; echo "dmesg $(faults)"; echo ESOAK_DONE; }
trap fin EXIT; trap 'exit 4' INT TERM HUP
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
for kv in "$@"; do case $kv in cfg.*) k=${kv#cfg.}; k=${k%%=*}; keys="$keys $k"; line $k false ${kv#*=};; *) setprop debug.mesa.panvk.${kv%%=*} ${kv#*=};; esac; done
echo "#### $l $rom $(date +%T) $* driver $(md5sum /data/data/$P/files/gpu_driver/libvulkan_panfrost.so | cut -c1-8)"
sh edenrun.sh $l $rom 45 | tail -1; pid=$(pidof $P); [ -n "$first" ] && sh edenpad.sh $first > /dev/null
i=0; e=$(($(date +%s) + min * 60)); while [ $(date +%s) -lt $e ]; do i=$((i + 1))
  dumpsys SurfaceFlinger --timestats -clear -enable > /dev/null; rm -f eden/stop
  (while [ ! -e eden/stop ]; do cat $G/cur_freq; sleep 0.5; done > eden/esoak.clk) &
  m=$(($(date +%s) + 60)); while [ $(date +%s) -lt $m ] && [ "$(pidof $P)" = "$pid" ]; do sh edenpad.sh $loop > /dev/null || sleep 5; done
  dumpsys SurfaceFlinger --timestats -dump > eden/esoak-ts.txt; dumpsys SurfaceFlinger --timestats -disable > /dev/null; touch eden/stop; sleep 1
  echo "min $i: $(awk '/layerName/ {y = (/miHoYo|yuzu/ && /SurfaceView|BLAST/)} y && /averageFPS/ {printf "fps %s ", $3} y && /present2present histogram/ {getline; for (i = 1; i <= NF; i++) {split($i, a, "="); if (a[2] > 0) printf " %s", $i}; exit}' eden/esoak-ts.txt) | gpu $(awk '{s += $1} END {printf "%d", s / NR / 1e6}' eden/esoak.clk) MHz | $(dumpsys thermalservice | grep -m1 -o 'mValue=[0-9.]*') faults $(faults)"
  [ "$(pidof $P)" = "$pid" ] || { echo "$l: Eden is gone after $((i)) min"; exit 6; }
  [ "$(faults)" = 0 ] || exit 5; [ $((i % 5)) = 1 ] && screencap -p $C/$l-$i.png
done
echo "$l: still running after $min min"; screencap -p $C/$l-end.png
