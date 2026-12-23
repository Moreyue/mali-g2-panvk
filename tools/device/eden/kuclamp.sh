#!/system/bin/sh
# Kirby walking, one session: does a utilization clamp (uclamp.min, what sched_setattr sets) bring a busy thread of Eden onto
# cpu8-9, and do these then clock up? In turns, 25 s each: def (as it is), and for every mode given <thread>:<min>[:<hex mask>],
# e.g. VulkanWorker:1024 or VulkanWorker:1024:300. Run it under ecfg.sh with CAP/CAP8 for the clocks of a warm tablet: the
# limits stay in force. Prints present intervals, clocks and where the thread ran.
# usage: [ROUNDS=2] sh kuclamp.sh <label> <mode>... [prop=value...]
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; cd $R; L=${1:?usage}; shift
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid $P > /dev/null; then echo busy; echo KUCLAMP_DONE; exit 3; fi
trap 'timeout 20 am force-stop $P; for p in $(getprop | grep -o "debug\.mesa\.[a-z0-9.]*" | sort -u); do setprop $p ""; done; echo KUCLAMP_DONE' EXIT; trap 'exit 4' INT TERM HUP
modes=def; for kv in "$@"; do case $kv in *=*) setprop debug.mesa.panvk.${kv%%=*} ${kv#*=};; *) modes="$modes $kv";; esac; done
for c in 4 8; do d=/sys/devices/system/cpu/cpufreq/policy$c; echo "policy$c $(cat $d/scaling_governor) $(cat $d/cpuinfo_max_freq) capacity $(cat /sys/devices/system/cpu/cpu$c/cpu_capacity)"; done
sh edenrun.sh $L kirby-forgotten-land.nsp 45 | tail -1; sh edenpad.sh A wait:25 > /dev/null
p=$(pidof $P); [ -n "$p" ] || { echo "no game"; exit 5; }
tid() { for d in /proc/$p/task/*; do [ "$(cat $d/comm 2> /dev/null)" = "$1" ] && echo ${d##*/}; done | head -1; }
show() { grep -E 'uclamp' /proc/$1/sched | tr -s ' ' | tr '\n' ' '; }
r=0; while [ $r -lt ${ROUNDS:-2} ]; do r=$((r + 1)); for m in $modes; do
  [ $(sh touched.sh) -ge 60 ] || { echo touched; exit 4; }
  w=VulkanWorker; [ $m = def ] || { set -- $(echo $m | tr ':' ' '); w=$1; }
  t=$(tid $w); [ $r$m = 1def ] && show $t
  if [ $m != def ]; then uclampset -m $2 -p $t; taskset -p ${3:-3ff} $t > /dev/null; fi
  sleep 1; [ $r = 1 ] && [ $m != def ] && show $t
  (while [ ! -e eden/ucstop ]; do sed 's/.*) //' /proc/$p/task/$t/stat | cut -d' ' -f1,37; sleep 0.1; done > eden/uc-cpu.txt) &
  (while [ ! -e eden/ucstop ]; do echo $(cat /sys/devices/system/cpu/cpufreq/policy[048]/scaling_cur_freq); sleep 0.5; done > eden/uc-f.txt) &
  o=$(sh edenplay.sh $L-u stick:0:-1:3 stick:1:0:3 stick:0:1:3 stick:-1:0:3 rstick:1:0:3 stick:0:-1:3 stick:1:0:3 stick:0:1:3); touch eden/ucstop; sleep 1; rm -f eden/ucstop
  if [ $m != def ]; then uclampset -m ${U0:-0} -p $t; taskset -p 3ff $t > /dev/null; fi
  echo "$m $r fps $(echo "$o" | grep averageFPS | grep -o '[0-9.]*$' | tr '\n' ' ') $(echo "$o" | grep -o 'clock avg [0-9]*') cpu $(awk '{a+=$1;b+=$2;c+=$3} END {printf "%d/%d/%d", a/NR/1000, b/NR/1000, c/NR/1000}' eden/uc-f.txt) $w runs $(grep -c '^R' eden/uc-cpu.txt)/$(wc -l < eden/uc-cpu.txt) on $(grep '^R' eden/uc-cpu.txt | cut -d' ' -f2 | sort -n | uniq -c | awk '{printf "%s:%s ", $2, $1}') $(echo "$o" | grep -o 'faults [0-9]*')"
  echo "$o" | grep -E '^ ?[0-9]+ms=' | sed 's/[0-9]*ms=0 //g' | cut -c1-200
done; done
