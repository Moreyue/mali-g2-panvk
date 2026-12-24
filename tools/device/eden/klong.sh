#!/system/bin/sh
# Kirby for minutes, system governor: does it hold 60 fps once the tablet is warm? Per minute: rate, frame intervals, clocks,
# temperature, the busiest threads (% of a core); at each screen refresh rate also what was dropped and the time from present to screen (the screen goes to
# 120 Hz while a stick is moved). Standing and walking about where the save starts, or with ROUTE=1 on through the stage, with ROUTE=fly jumping over what is in the way
# (a still of every minute).
# Another game: ROM=<file in the rom folder>, SAVE=<title id> (its save is put back afterwards), FIRST="<pad steps after loading>",
# LOOP="<pad steps of a minute>", LOADS=<seconds it needs to start, 45>.
# ALT=1: PADCHK=adj (edenpad.sh) in every second minute, to see what the check costs.
# CAP4=<kHz>: the limit of cpu4-7 lowered to this in every second minute (the system's own limit stays in force), to see what the
# system's limit on a warm tablet costs.
# GMAX=<Hz>: the GPU's clock held at or below this in every second minute: does the tablet stay cooler, and is the GPU still fast enough? GALL=1: in every minute.
# BIG="3 4 7 8": in these minutes the app's bigcore.sh runs (one busy thread on cpu8-9), started when the first of them begins; what it did
# is printed when it stops.
# QUIET=1: nothing is sampled during a minute, and sgtotk/quiet tells the watcher on the PC not to list processes: are the stalls ours?
# usage: [ROUTE=1] sh klong.sh <label> <minutes> [prop=value... | cfg.<key>=<value>...]   on the installed driver (kb.sh installs one)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; C=$R/sgtotk/krun; G=/sys/class/devfreq/gpufreq_core; cd $R
CF=/storage/emulated/0/Android/data/$P/files/config/config.ini; KEEP=eden/config.kb; keys=; l=$1; min=$2; shift 2
[ -s $KEEP ] && { echo "$KEEP is there: a run was killed, look first"; exit 2; }
sv=; if [ -n "$SAVE" ]; then sv=$(ls -d /storage/emulated/0/Android/data/$P/files/nand/user/save/0000000000000000/*/$SAVE 2> /dev/null | head -1)
  [ -d eden/save.$SAVE ] && { echo "eden/save.$SAVE is there: a run was killed, look first"; exit 2; }; fi
T0=$(cut -d. -f1 /proc/uptime); T1=$(date +'%m-%d %H:%M:%S.000')
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence|qi_utils' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
[ $(sh touched.sh) -ge 60 ] || { echo touched; echo KLONG_DONE; exit 4; }
timeout 20 am force-stop $P; sleep 2; cp $CF $KEEP; [ -n "$sv" ] && cp -rp $sv eden/save.$SAVE
line() { sed -e "s|^$1\\\\default=.*|$1\\\\default=$2|" -e "s|^$1=.*|$1=$3|" $CF > eden/cfg.kb; [ -s eden/cfg.kb ] && cat eden/cfg.kb > $CF; rm -f eden/cfg.kb; }
fin() { [ -z "$BIG" ] || big off; [ -z "$CAP4" ] || cap4 off; touch eden/stop; [ -z "$GMAX" ] || { sleep 1; gtop; }; timeout 20 am force-stop $P; for k in $keys; do line $k "$(grep "^$k.default=" $KEEP | cut -d= -f2)" "$(grep "^$k=" $KEEP | cut -d= -f2)"; done
  if [ -n "$sv" ]; then sleep 1; for f in $(ls eden/save.$SAVE); do cat eden/save.$SAVE/$f > $sv/$f; done; diff -r eden/save.$SAVE $sv && rm -rf eden/save.$SAVE; fi
  cmp $KEEP $CF && rm -f $KEEP; for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done; echo "dmesg $(faults)"; logcat -d -T "$T1" | tee eden/klong.log | grep -o 'panvk pace: frame.*' | tail -n 60 | awk '{h = $17 > 12 ? 60 : 120; n[h]++; l[h] += $5; m[h] += $8; e[h] += $11; p[h] += $30; f[h] += $32; g[h] += $34; r[h] += $38; c[h] += $40; b[h] += $45}
    END {for (h in n) printf "pace %d Hz: %d x 10 s, %.2f presents/s, late %d, moved later %d, earlier %d; a frame: presenting %.2f ms, waiting for fences %.2f ms in %.2f; %d placed, left alone again %d times\n", h, n[h], r[h] / n[h], l[h], m[h], e[h], p[h] / n[h], f[h] / n[h], g[h] / n[h], c[h], b[h]}'
  grep -o 'panvk record: [ab].*' eden/klong.log | sort | uniq -c | head -8; rm -f eden/klong.log sgtotk/quiet; echo KLONG_DONE; }
L4=/sys/devices/system/cpu/cpufreq/policy4/scaling_max_freq
B=/sys/class/power_supply; W="$B/usb/current_now $B/usb/voltage_now $B/battery/current_now $B/battery/voltage_now /sys/class/devfreq/ddr_devfreq/cur_freq ${G%core}top/cur_freq"
cap4() { [ "$1" = on ] && echo $CAP4 > $L4 || cat ${L4%/*}/cpuinfo_max_freq > $L4; } # ours only: the system's own limit stays in force (ecfg.sh)
big() { if [ "$1" = on ]; then [ -n "$bigon" ] || { bigon=1; (setsid sh bigcore.sh start $P > eden/big.log 2>&1 < /dev/null &); }
  elif [ -n "$bigon" ]; then bigon=; sh bigcore.sh stop > /dev/null; sed 's/^/  big: /' eden/big.log; fi; }
gtop() { tr ' ' '\n' < $G/available_frequencies | grep . | sort -n | tail -1 > $G/max_freq; }
vs() { grep -h ^voluntary /dev/null $(grep -l '^VSyncThread$' /proc/$(pidof $P)/task/*/comm 2> /dev/null | head -1 | sed 's/comm$/status/') 2> /dev/null | tr -dc 0-9; } # Eden's vsync: is speed_limit in force?
ticks() { awk '{n = $0; sub(/^[0-9]+ \(/, "", n); a = n; sub(/\) [A-Z] .*/, "", n); sub(/.*\) /, "", a); split(a, f, " "); gsub(/ /, "_", n); print $1, n, f[12] + f[13]}' /proc/$(pidof $P)/task/*/stat /proc/$(pidof surfaceflinger)/stat 2> /dev/null; }
trap fin EXIT; trap 'exit 4' INT TERM HUP
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
for kv in "$@"; do case $kv in cfg.*) k=${kv#cfg.}; k=${k%%=*}; keys="$keys $k"; line $k false ${kv#*=};; *) setprop debug.mesa.panvk.${kv%%=*} ${kv#*=};; esac; done
echo "#### $l $(date +%T) $* driver $(md5sum /data/data/$P/files/gpu_driver/libvulkan_panfrost.so | cut -c1-8)"
sh edenrun.sh $l ${ROM:-kirby-forgotten-land.nsp} ${LOADS:-45} | tail -1; [ -n "$ROM" ] || FIRST="A wait:25"; [ -n "$FIRST" ] && sh edenpad.sh $FIRST > /dev/null
i=0; while [ $i -lt $min ]; do i=$((i + 1))
  [ $(sh touched.sh) -ge 60 ] || { echo touched; exit 4; }
  [ -z "$QUIET" ] || { export PADCHK=adj; : > sgtotk/quiet; }
  [ -z "$CAP4" ] || { [ $((i % 2)) = 0 ] && cap4 on || cap4 off; }
  [ -z "$BIG" ] || case " $BIG " in *" $i "*) big on;; *) big off;; esac
  gm=; [ -z "$GMAX" ] || { [ -n "$GALL" ] || [ $((i % 2)) = 0 ] && gm=$GMAX || gtop; }
  [ -z "$ALT" ] || { export PADCHK=; [ $((i % 2)) = 1 ] || export PADCHK=adj; }
  dumpsys SurfaceFlinger --timestats -clear -enable > /dev/null; : > eden/klong.clk; : > eden/klong.pw; rm -f eden/stop; v0=$(vs); ticks > eden/klong.t0; u0=$(cut -d' ' -f1 /proc/uptime)
  if [ -n "$QUIET" ]; then sleep 1; echo "$(cat $G/cur_freq) 0" > eden/klong.clk; dumpsys SurfaceFlinger --timestats -clear > /dev/null; else
  (while [ ! -e eden/stop ]; do [ -z "$gm" ] || [ $(cat $G/max_freq) -le $gm ] || echo $gm > $G/max_freq; echo "$(cat $G/cur_freq) $(cat /sys/devices/system/cpu/cpufreq/policy*/scaling_cur_freq | tr '\n' ' ')"; echo $(cat $W) >&3; sleep 0.5; done > eden/klong.clk 3> eden/klong.pw) & fi
  if [ -n "$ROM" ]; then m=$(($(date +%s) + 55)); while [ $(date +%s) -lt $m ]; do sh edenpad.sh ${LOOP:-wait:55} > /dev/null || break; done
  elif [ "$ROUTE" = fly ]; then sh edenpad.sh fly:0:-1:7 stick:0:-1:3 fly:0.4:-1:7 stick:0:-1:3 fly:0:-1:7 X fly:-0.4:-1:7 stick:0:-1:3 fly:0:-1:7 wait:3 > /dev/null
  elif [ -n "$ROUTE" ]; then sh edenpad.sh stick:0:-1:8 B stick:0:-1:4 B stick:0.3:-1:8 B stick:0:-1:8 B stick:-0.3:-1:8 B stick:0:-1:8 wait:4 > /dev/null
  else sh edenpad.sh wait:20 stick:0:-1:3 stick:1:0:3 stick:0:1:3 stick:-1:0:3 rstick:1:0:4 rstick:-1:0:4 stick:0:-1:3 stick:1:0:3 stick:0:1:3 stick:-1:0:3 wait:5 > /dev/null; fi
  ticks > eden/klong.t1; u1=$(cut -d' ' -f1 /proc/uptime); v1=$(vs); dumpsys SurfaceFlinger --timestats -dump > eden/klong-ts.txt; dumpsys SurfaceFlinger --timestats -disable > /dev/null; touch eden/stop; sleep 1
  echo "min $i: $(awk '/^displayRefreshRate/ {hz = $3} /layerName/ {y = (/miHoYo|yuzu/ && /SurfaceView|BLAST/)} y && /droppedFrames/ {d = $3}
      y && /averageFPS/ {printf "%s%sHz fps %s ", n++ ? "; " : "", hz, $3} y && /present2present histogram/ {getline; for (i = 1; i <= NF; i++) {split($i, a, "="); if (a[2] > 0) printf " %s", $i}}
      y && /post2present histogram/ {getline; t = f = 0; for (i = 1; i <= NF; i++) {split($i, a, "="); t += a[1] * a[2]; f += a[2]} printf " (dropped %d, to screen %.1f)", d, f ? t / f : 0}' eden/klong-ts.txt) | $(awk '{for (i = 1; i <= NF; i++) s[i] += $i; n = NF} END {printf "gpu %d cpu", s[1] / NR / 1e6; for (i = 2; i <= n; i++) printf " %d", s[i] / NR / 1000}' eden/klong.clk) MHz | $(dumpsys thermalservice | grep -m1 -o 'mValue=[0-9.]*') faults $(faults) | $(awk -v t=$u0 -v u=$u1 'NR == FNR {a[$1] = $3; next} {d = $3 - a[$1]; if (d > (u - t) * 10 || $2 == "surfaceflinger") print int(d / (u - t) + 0.5), $2}' eden/klong.t0 eden/klong.t1 | sort -rn | awk 'NR <= 6 || /surfaceflinger/ {printf "%s %s%% ", $2, $1}')"
  pidof perfetto > /dev/null && echo "  a system trace is running (perfetto): it records every thread switch, do not count this minute"
  echo "  caps $(cat /sys/devices/system/cpu/cpufreq/policy*/scaling_max_freq | awk '{printf "%d ", $1 / 1000}')MHz | $(for z in /sys/class/thermal/thermal_zone*; do case $(cat $z/type) in quiet_therm|display_therm|cpu_therm|batt_temp) echo "$(cat $z/type) $(($(cat $z/temp) / 100))";; esac; done | awk '{printf "%s %.1f ", $1, $2 / 10}')$(awk 'NF == 6 {u += $1 * $2; b += $3 * $4; d += $5; t += $6; n++} END {if (n) printf "| from the charger %.2f W, battery %.2f W | memory %d GPU top %d MHz", u / n / 1e12, b / n / 1e12, d / n / 1e6, t / n / 1e6}' eden/klong.pw) | vsync $(echo "$v0 $v1 $u0 $u1" | awk 'NF == 4 {printf "%.0f", ($2 - $1) / ($4 - $3)}')/s"
  [ "$(faults)" = 0 ] || exit 5; [ -n "$ROUTE" ] && screencap -p $C/$l-$i.png
  pidof $P > /dev/null || { echo "Eden is gone"; exit 6; }
done
screencap -p $C/$l-end.png
