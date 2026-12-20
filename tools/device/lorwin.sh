#!/system/bin/sh
# lorbench.sh LOR_MAP_HOOK: what really reaches the screen from the moment the save loads, about once a second:
# the number of new frames SurfaceFlinger presented (--latency, the actual present times), next to Xiaomi's frame cap
# (/data/system/mcd/df), the board sensor it follows, and the clocks. Xiaomi caps the game at 60 once the board is warm,
# so an average over a fixed window says little; the summary line only uses the samples without a cap.
# LORWIN_TRACE=<directory>: the part of the u_trace CSV in it (ut-*.csv) written between second 10 and 12, so before the
# cap, goes to <label>-trace.csv.gz.
# LORWIN_SCHED=1: one second of scheduler events and ioctls from second 9 on (its own ftrace instance) goes to
# <label>-sched.txt.gz, read with tools/analysis/lorsched.py. LORWIN_PRIME="cmd main g82": put these threads (the
# command processor, the guest's main thread, the busiest guest thread 82beca90) on the two prime cores; prices what the
# scheduler leaves unused.
# vote=<valid>:<MHz>:p<policy>: what Xiaomi's scheduler service asks of the GPU clock governor; load is the governor's own
# number, range the clock limits.
# usage: sh lorwin.sh <label> [seconds, default 60]; writes $LORSYS_OUT/<label>-win.txt (samples) and -sys.txt (summary)
R=/data/local/tmp/mali-g2; C=${LORSYS_OUT:-$R/sgtotk/lorsys}; l=${1:?label}; secs=${2:-60}; P=io.github.freefrank.lostodyssey
mkdir -p $C; G=/sys/class/devfreq/gpufreq_core; T=/sys/class/devfreq/gpufreq_top; DD=/sys/class/devfreq/ddr_devfreq; Q=/sys/devices/system/cpu/cpufreq
th() { cat /proc/$(pidof $P)/task/*/stat 2>/dev/null | sed 's/(\(.*\)) /\1|/; s/ /_/' | awk -F'|' '{n=$1; split($2,a," "); sub(/_/," ",n); split(n,b," "); print b[1], a[12]+a[13], a[37], substr(n,length(b[1])+2)}'; }
w=$C/$l-win.txt; : > $w; last=0; z0=; z1=; t0=$(cut -d. -f1 /proc/uptime); L=; tu=
while :; do
  t=$(($(cut -d. -f1 /proc/uptime) - t0)); [ $t -ge $secs ] && break; [ -n "$(pidof $P)" ] || break
  [ -z "$L" ] && L=$(dumpsys SurfaceFlinger --list | grep -o "[0-9a-f]* SurfaceView\[$P/[^]]*\](BLAST)#[0-9]*" | tail -1)
  # present times: skip the header, zeros and the not yet presented ones
  set -- $(dumpsys SurfaceFlinger --latency "$L" | awk -v last=$last 'NR > 1 && $2 > 0 && $2 < 9e18 && $2 > last {n++; if (!f) f = $2; if (p && $2 - p > g) g = $2 - p; p = $2} END {printf "%d %.0f %.0f %.2f\n", n, p - last, p, g / 1e6}')
  if [ ${1:-0} -gt 0 ]; then
    [ $last != 0 ] && echo "$t $1 $2 $4 cap=$(sed "s/^$P //; s/total.*//" /data/system/mcd/df | tr -d '\n') board=$(cat /sys/class/thermal/thermal_message/board_sensor_temp) gpu=$(($(cat $G/cur_freq) / 1000000)) top=$(($(cat $T/cur_freq) / 1000000)) ddr=$(sed 's/000000$//' $DD/cur_freq) cpu=$(cat $Q/policy0/scaling_cur_freq $Q/policy4/scaling_cur_freq $Q/policy8/scaling_cur_freq | tr '\n' '/') lim=$(cat $Q/policy4/scaling_max_freq $Q/policy8/scaling_max_freq | tr '\n' '/') soc=$(cat /sys/class/thermal/thermal_zone0/temp) vote=$(cat $G/dynamic/user_valid):$(($(cat $G/dynamic/user_freq) / 1000000)):p$(cat $G/dynamic/policy_index) load=$(cat $G/dynamic/util) range=$(($(cat $G/min_freq) / 1000000))-$(($(cat $G/max_freq) / 1000000))" >> $w
    last=$3
  fi
  if [ -n "$LORWIN_TRACE" ] && [ -z "$z1" ]; then
    f=$(ls -t $LORWIN_TRACE/ut-*.csv 2>/dev/null | head -1)
    if [ -z "$z0" ]; then [ $t -ge 10 ] && z0=$(stat -c %s "$f")
    elif [ $t -ge 12 ]; then z1=$(stat -c %s "$f"); { head -1 "$f"; tail -c +$z0 "$f" | head -c $((z1 - z0)); } | gzip > $C/$l-trace.csv.gz; fi
  fi
  if [ -n "$LORWIN_PRIME" ] && [ -z "$pr" ] && [ $t -ge 2 ]; then
    pr=1; p=$(pidof $P)
    for n in $LORWIN_PRIME; do
      case $n in cmd) c='GPU CmdProc';; main) c='Guest Main';; g82) c='Guest 82beca90';; *) continue;; esac
      i=$(grep -lx "$c" /proc/$p/task/*/comm | sed 's,/comm,,' | while read d; do echo "$(sed 's/.*) //' $d/stat | awk '{print $12 + $13}') ${d##*/}"; done | sort -rn | head -1 | cut -d' ' -f2)
      taskset -p 300 $i > /dev/null && echo "prime $n $i $(taskset -p $i)"
    done > $C/$l-prime.txt
  fi
  if [ -n "$LORWIN_SCHED" ] && [ -z "$sc" ] && [ $t -ge 9 ]; then
    sc=1; I=/sys/kernel/tracing/instances/lor; mkdir -p $I; echo 16384 > $I/buffer_size_kb; echo 'id == 29' > $I/events/raw_syscalls/sys_enter/filter
    for e in sched/sched_switch sched/sched_waking raw_syscalls/sys_enter; do echo 1 > $I/events/$e/enable; done
    echo 1 > $I/tracing_on; sleep 1; echo 0 > $I/tracing_on; echo 0 > $I/events/enable
    gzip -c $I/trace > $C/$l-sched.txt.gz; rmdir $I
  fi
  # once at second 15: how SurfaceFlinger composes (CLIENT layers use the GPU next to the game) and how much free
  # memory is left in 2 MiB blocks (order 9 of /proc/buddyinfo), the two things that change from launch to launch
  if [ -z "$sf" ] && [ $t -ge 15 ]; then
    sf=1; { dumpsys SurfaceFlinger | sed -n '/HWC layers/,/^$/p' | grep -v -e '-----' -e 'Layer name' | head -40
      grep -E 'Normal|Movable' /proc/buddyinfo; } > $C/$l-sf.txt
  fi
  # GPU active time per uid from second 15 to 25 (dumpsys gpu --gpuwork): other apps using the GPU next to the game
  if [ -z "$gw" ] && [ $t -ge 15 ]; then gw=$(dumpsys gpu --gpuwork | awk 'NF == 4 && $1 == 0 {print $2, $3}')
  elif [ -n "$gw" ] && [ ! -e $C/$l-gw.txt ] && [ $t -ge 25 ]; then
    { echo "$gw"; echo END; dumpsys gpu --gpuwork | awk 'NF == 4 && $1 == 0 {print $2, $3}'; } |
      awk '$1 == "END" {e = 1; next} !e {a[$1] = $2; next} {d = ($2 - a[$1]) / 1e6; if (d > 50) printf "uid%s=%.0fms ", $1, d}' > $C/$l-gw.txt
  fi
  # threads over 10 s from the 12th second on
  if [ -z "$tu" ] && [ $t -ge 12 ]; then th > $C/$l-th0; tu=$(cut -d' ' -f1 /proc/uptime)
  elif [ -n "$tu" ] && [ ! -e $C/$l-th1 ] && [ $t -ge 22 ]; then th > $C/$l-th1; tv=$(cut -d' ' -f1 /proc/uptime); fi
  sleep 0.6
done
{
  awk -v l=$l '{split($5,c,"="); split($6,b,"="); k = (c[2] + 0 > 0 && c[2] + 0 < 120) ? "capped" : "free"; if ($1 < 8 || $2 > 125) next
      n[k] += $2; d[k] += $3; s[k]++; f = $2 * 1e9 / $3; if (!(k in lo) || f < lo[k]) lo[k] = f; if (f > hi[k]) hi[k] = f; if ($4 > g[k]) g[k] = $4; b0 = b0 ? b0 : b[2]; bl[k] = b[2]}
    END {for (k in n) printf "%s WIN %s fps=%.1f min=%.1f max=%.1f worst_gap_ms=%.1f samples=%d secs=%.1f board=%d..%d\n", l, k, n[k] * 1e9 / d[k], lo[k], hi[k], g[k], s[k], d[k] / 1e9, b0, bl[k]}' $w
  [ -e $C/$l-th1 ] && echo "$l threads $(awk -v d=$(echo "$tu $tv" | awk '{print $2-$1}') 'NR==FNR{t[$1]=$2;next} {v=($2-t[$1])/d; n=$4; for(i=5;i<=NF;i++)n=n" "$i; if(v>=4) printf "%.0f%% cpu%s %s\n",v,$3,n}' $C/$l-th0 $C/$l-th1 | sort -rn | head -14 | tr '\n' ';')"
  [ -e $C/$l-gw.txt ] && echo "$l gpuwork 10 s $(cat $C/$l-gw.txt)"
} > $C/$l-sys.txt
rm -f $C/$l-th0 $C/$l-th1
