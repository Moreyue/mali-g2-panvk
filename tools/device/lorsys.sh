#!/system/bin/sh
# lorbench.sh LOR_SAMPLE_HOOK: samples the system while LOR runs: CPU time of every thread over 20 s (% of one core), clocks
# of the CPU clusters, GPU and DDR, the clusters' limits, temperature, Xiaomi's frame cap (/data/system/mcd/df), and one
# screenshot at the end. usage: sh lorsys.sh <label>; writes $LORSYS_OUT/<label>-sys.txt (default $R/sgtotk/lorsys)
R=/data/local/tmp/mali-g2; C=${LORSYS_OUT:-$R/sgtotk/lorsys}; l=${1:?label}; P=io.github.freefrank.lostodyssey
mkdir -p $C; p=$(pidof $P); [ -n "$p" ] || exit 1
G=/sys/class/devfreq/gpufreq_core; DD=/sys/class/devfreq/ddr_devfreq; Q=/sys/devices/system/cpu/cpufreq
th() { cat /proc/$p/task/*/stat 2>/dev/null | sed 's/(\(.*\)) /\1|/; s/ /_/' | awk -F'|' '{n=$1; split($2,a," "); sub(/_/," ",n); split(n,b," "); print b[1], a[12]+a[13], a[37], substr(n,length(b[1])+2)}'; }
d0=$(cat /data/system/mcd/df | tr '\n' ' ')
th > $C/$l-th0; u0=$(cut -d' ' -f1 /proc/uptime)
n=20; while [ $n -gt 0 ]; do n=$((n - 1))
  echo "$(cat $G/cur_freq) $(cat $DD/cur_freq) $(cat $Q/policy0/scaling_cur_freq $Q/policy4/scaling_cur_freq $Q/policy8/scaling_cur_freq $Q/policy4/scaling_max_freq $Q/policy8/scaling_max_freq | tr '\n' ' ') $(cat /sys/class/thermal/thermal_zone0/temp) $(cat /sys/class/devfreq/l3_devfreq/cur_freq)"
  sleep 1; done > $C/$l-clk.txt
th > $C/$l-th1; u1=$(cut -d' ' -f1 /proc/uptime)
{
  awk -v l=$l '{for(i=1;i<=NF;i++)s[i]+=$i;n++} END{if(n)printf "%s clk gpu=%d ddr=%d cpu=%d/%d/%d limits cpu4=%d cpu8=%d t=%d l3=%d\n",l,s[1]/n/1e6,s[2]/n/1e6,s[3]/n/1e3,s[4]/n/1e3,s[5]/n/1e3,s[6]/n/1e3,s[7]/n/1e3,s[8]/n/1e3,s[9]/n/1e6}' $C/$l-clk.txt
  echo "$l threads $(awk -v d=$(echo "$u0 $u1" | awk '{print $2-$1}') 'NR==FNR{t[$1]=$2;next} {v=($2-t[$1])/d; n=$4; for(i=5;i<=NF;i++)n=n" "$i; if(v>=4) printf "%.0f%% cpu%s %s\n",v,$3,n}' $C/$l-th0 $C/$l-th1 | sort -rn | head -14 | tr '\n' ';')"
  echo "$l frame cap before [$d0] after [$(cat /data/system/mcd/df | tr '\n' ' ')]"
} > $C/$l-sys.txt
rm -f $C/$l-th0 $C/$l-th1
