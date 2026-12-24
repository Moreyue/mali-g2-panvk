#!/system/bin/sh
# Kirby walking, one session: does a utilization clamp (uclamp.min, what sched_setattr sets) bring a busy thread of Eden onto
# cpu8-9, and do these then clock up? In turns, 25 s each: def (as it is), and for every mode given <thread>:<min>[:<hex mask>],
# e.g. VulkanWorker:1024 or VulkanWorker:1024:300 (two threads: GPU+VulkanWorker:1024:300), or auto:<min>: the app's bigcore.sh
# chooses the thread itself (started 15 s before). What it would look at is printed for every def (its watch). Run it under ecfg.sh with CAP/CAP8 for the clocks of a warm tablet: the
# limits stay in force. Prints present intervals, clocks, power and where the (first) thread ran.
# usage: [ROUNDS=2] sh kuclamp.sh <label> <mode>... [prop=value...]
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; cd $R; L=${1:?usage}; shift
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid $P > /dev/null; then echo busy; echo KUCLAMP_DONE; exit 3; fi
trap 'sh bigcore.sh stop > /dev/null; timeout 20 am force-stop $P; for p in $(getprop | grep -o "debug\.mesa\.[a-z0-9.]*" | sort -u); do setprop $p ""; done; echo KUCLAMP_DONE' EXIT; trap 'exit 4' INT TERM HUP
modes=def; for kv in "$@"; do case $kv in *=*) setprop debug.mesa.panvk.${kv%%=*} ${kv#*=};; *) modes="$modes $kv";; esac; done
for c in 4 8; do d=/sys/devices/system/cpu/cpufreq/policy$c; echo "policy$c $(cat $d/scaling_governor) $(cat $d/cpuinfo_max_freq) capacity $(cat /sys/devices/system/cpu/cpu$c/cpu_capacity)"; done
sh edenrun.sh $L kirby-forgotten-land.nsp 45 | tail -1; sh edenpad.sh A wait:25 > /dev/null
p=$(pidof $P); [ -n "$p" ] || { echo "no game"; exit 5; }
tid() { for d in /proc/$p/task/*; do [ "$(cat $d/comm 2> /dev/null)" = "$1" ] && echo ${d##*/}; done | head -1; }
show() { grep -E 'uclamp' /proc/$1/sched | tr -s ' ' | tr '\n' ' '; }
B=/sys/class/power_supply; W="$B/usb/current_now $B/usb/voltage_now $B/battery/current_now $B/battery/voltage_now"
r=0; while [ $r -lt ${ROUNDS:-2} ]; do r=$((r + 1)); for m in $modes; do
  [ $(sh touched.sh) -ge 60 ] || { echo touched; exit 4; }
  w=VulkanWorker; ws=; case $m in def) ;; auto:*) (setsid sh bigcore.sh start $P ${m#*:} > eden/big.log 2>&1 < /dev/null &); sleep 15;; *) set -- $(echo $m | tr ':' ' '); ws=$(echo $1 | tr '+' ' '); w=${1%%+*};; esac
  t=$(tid $w); [ $r$m = 1def ] && show $t
  for x in $ws; do x=$(tid $x); uclampset -m $2 -p $x; taskset -p ${3:-3ff} $x > /dev/null; done
  [ ${m%%:*} = auto ] || (sh bigcore.sh watch $P 6 > eden/big.log 2>&1 &)
  sleep 1; [ $r = 1 ] && [ $m != def ] && show $t
  (while [ ! -e eden/ucstop ]; do sed 's/.*) //' /proc/$p/task/$t/stat | cut -d' ' -f1,37; sleep 0.1; done > eden/uc-cpu.txt) &
  (while [ ! -e eden/ucstop ]; do echo $(cat /sys/devices/system/cpu/cpufreq/policy[048]/scaling_cur_freq); echo $(cat $W) >&3; sleep 0.5; done > eden/uc-f.txt 3> eden/uc-w.txt) &
  o=$(sh edenplay.sh $L-u stick:0:-1:3 stick:1:0:3 stick:0:1:3 stick:-1:0:3 rstick:1:0:3 stick:0:-1:3 stick:1:0:3 stick:0:1:3); touch eden/ucstop; sleep 1; rm -f eden/ucstop
  for x in $ws; do x=$(tid $x); uclampset -m ${U0:-0} -p $x; taskset -p 3ff $x > /dev/null; done
  case $m in auto:*) echo "  bigcore: $(sh bigcore.sh status)"; sh bigcore.sh stop > /dev/null;; esac
  echo "$m $r fps $(echo "$o" | grep averageFPS | grep -o '[0-9.]*$' | tr '\n' ' ') $(echo "$o" | grep -o 'clock avg [0-9]*') cpu $(awk '{a+=$1;b+=$2;c+=$3} END {printf "%d/%d/%d", a/NR/1000, b/NR/1000, c/NR/1000}' eden/uc-f.txt) $(awk 'NF == 4 {s += $1 * $2 - $3 * $4; n++} END {if (n) printf "%.2f W", s / n / 1e12}' eden/uc-w.txt) $w runs $(grep -c '^R' eden/uc-cpu.txt)/$(wc -l < eden/uc-cpu.txt) on $(grep '^R' eden/uc-cpu.txt | cut -d' ' -f2 | sort -n | uniq -c | awk '{printf "%s:%s ", $2, $1}') $(echo "$o" | grep -o 'faults [0-9]*')"
  echo "$o" | grep -E '^ ?[0-9]+ms=' | sed 's/[0-9]*ms=0 //g' | cut -c1-200
  case $m in def|auto:*) cut -c1-330 eden/big.log;; *) sed -n '2p;5p' eden/big.log | cut -c1-330;; esac
done; done
