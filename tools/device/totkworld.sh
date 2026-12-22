#!/system/bin/sh
# One TOTK run inside the game world: loads the newest save (the one on the tablet is there for tests), stands still or
# plays MOVE, samples counters and clocks (with the GPU load in %, dynamic/util, from 2026-12-21) after the warm-up.
# Built on totkbench.sh.
# usage: su -c sh totkworld.sh <hz|gov> <label> <tag|vendor> <out dir> [LARECOMP_X=v,...]
# Environment: WARM (default 110 s), SAMP (40 s), MOVE (more LARECOMP_INPUT, e.g. 2200:STICK_UP:600), SHOTS (seconds of
# screenshots, default "WARM+SAMP-5"), SMALL (e.g. 6: shrink them that many times, .ppm.gz), GPU_PAGES (the watchdog's limit, 4 KiB pages; an imported heap counts), DDR (hz to hold the DDR at when the GPU is pinned, default 2750000000).
R=/data/local/tmp/mali-g2; T=/storage/emulated/0/Download/panvk-totk
hz=${1:?hz or gov}; l=${2:?label}; tag=${3:?tag}; C=${4:?out dir}; x=${5:-}
WARM=${WARM:-110}; SAMP=${SAMP:-40}; G=/sys/class/devfreq/gpufreq_core; DD=/sys/class/devfreq/ddr_devfreq
SHOTS=${SHOTS:-$((WARM + SAMP - 5))}
mkdir -p $C
# The input goes last: its commas are part of it.
env="${x:+$x,}LARECOMP_INPUT=600:A:6,750:A:6,900:A:6,1100:A:6,1300:A:6,1500:A:6${MOVE:+,$MOVE}"
sh $R/unlocked.sh || exit 1
cmd statusbar collapse
if [ $hz != gov ]; then
  sh $R/pinfreq.sh $hz $((WARM + SAMP + 5)) > /dev/null 2>&1 &
  sh $R/pinfreq.sh ${DDR:-2750000000} $((WARM + SAMP + 5)) 0 $DD > /dev/null 2>&1 &
fi
( for s in $SHOTS; do echo $s; done | { p=0; while read s; do sleep $((s - p)); p=$s; if [ -n "$SMALL" ]; then screencap | $R/bin/shot_small $SMALL | gzip > $C/$l-$s.ppm.gz; else screencap -p $C/$l-$s.png; fi; done; } ) &
( sleep $WARM; dumpsys window | grep -m1 'mCurrentFocus=' > $C/$l-focus.txt
  n=$((SAMP / 2 - 1)); while [ $n -gt 0 ]; do n=$((n-1))
    echo "$(cat $G/cur_freq) $(cat /sys/class/devfreq/gpufreq_top/cur_freq) $(cat $G/dynamic/user_freq | tr -d '\n') $(cat $DD/cur_freq) $(cat /sys/class/devfreq/l3_devfreq/cur_freq) $(cat /sys/devices/system/cpu/cpufreq/policy0/scaling_cur_freq /sys/devices/system/cpu/cpufreq/policy4/scaling_cur_freq /sys/devices/system/cpu/cpufreq/policy8/scaling_cur_freq | tr '\n' ' ') $(cat /sys/class/thermal/thermal_zone0/temp) $(cat $G/dynamic/util)"
    sleep 2; done > $C/$l-clk.txt ) &
# The busiest thread (TOTKDroid's render thread) every 0.5 s: its cpu, that cpu's clock and the cluster's clock limit (kHz)
( sleep $WARM; p=$(pidof com.totkrecompandroid); th=$(for d in /proc/$p/task/*; do echo "$(sed 's/.*) //' $d/stat | cut -d' ' -f12) ${d##*/}"; done | sort -rn | head -1 | cut -d' ' -f2)
  n=$((SAMP * 2 - 4)); while [ $n -gt 0 ]; do n=$((n-1))
    c=$(sed 's/.*) //' /proc/$p/task/$th/stat | cut -d' ' -f37); q=/sys/devices/system/cpu/cpu$c/cpufreq
    echo "$c $(cat $q/scaling_cur_freq) $(cat $q/scaling_max_freq) $(cat /sys/devices/system/cpu/cpufreq/policy4/scaling_max_freq) $(cat /sys/devices/system/cpu/cpufreq/policy8/scaling_max_freq)"
    sleep 0.5; done > $C/$l-render.txt ) &
# CPU time of every thread over 20 s, in % of one core
( sleep $((WARM + 3)); p=$(pidof com.totkrecompandroid); th() { cat /proc/$p/task/*/stat 2>/dev/null | sed 's/(\(.*\)) /\1|/; s/ /_/' | awk -F'|' '{n=$1; split($2,a," "); sub(/_/," ",n); split(n,b," "); print b[1], a[12]+a[13], a[37], substr(n,length(b[1])+2)}'; }
  th > $C/$l-th0; u0=$(cut -d' ' -f1 /proc/uptime); sleep 20; th > $C/$l-th1; u1=$(cut -d' ' -f1 /proc/uptime)
  awk -v d=$(echo "$u0 $u1" | awk '{print $2-$1}') 'NR==FNR{t[$1]=$2;next} {v=($2-t[$1])/d; n=$4; for(i=5;i<=NF;i++)n=n" "$i; if(v>=3) printf "%.0f%% cpu%s %s\n",v,$3,n}' $C/$l-th0 $C/$l-th1 | sort -rn | head -14 > $C/$l-threads.txt; rm -f $C/$l-th0 $C/$l-th1 ) &
( sleep $((WARM + 2)); for i in 1 2 3 4 5; do $R/bin/counter_percore > $C/$l-cnt$i.json 2> /dev/null; done ) &
TOTK_GPU_LIMIT_PAGES=${GPU_PAGES:-786432} sh $R/totkbench.sh $tag $WARM $SAMP "$env" 2>&1 | grep -E "fps_mean|WATCHDOG|exited" | sed "s/^/$l /"
wait
lf=$(ls -t $T/*-*.log | head -1); cp $lf $C/$l.log
awk -v l=$l '{for(i=1;i<=NF;i++)s[i]+=$i;n++} END{if(n)printf "%s clk gpu=%d top=%d user=%d ddr=%d l3=%d cpu=%d/%d/%d t=%d util=%d\n",l,s[1]/n/1e6,s[2]/n/1e6,s[3]/n/1e6,s[4]/n/1e6,s[5]/n/1e6,s[6]/n/1e3,s[7]/n/1e3,s[8]/n/1e3,s[9]/n/1e3,s[10]/n}' $C/$l-clk.txt
awk -v l=$l '{n++; c[$1<4?0:$1<8?4:8]++; f+=$2; a+=$4; b+=$5} END{if(n) printf "%s render thread: cpu0-3 %d%% cpu4-7 %d%% cpu8-9 %d%%, clock %d MHz, limits cpu4 %d cpu8 %d MHz\n",l,100*c[0]/n,100*c[4]/n,100*c[8]/n,f/n/1e3,a/n/1e3,b/n/1e3}' $C/$l-render.txt
echo "$l threads $(head -9 $C/$l-threads.txt | tr '\n' ';')"
