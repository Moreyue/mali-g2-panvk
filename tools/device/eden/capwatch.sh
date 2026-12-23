#!/system/bin/sh
# Clock and highest allowed clock (MHz) of the three CPU clusters and the GPU every 2 s to sgtotk/capwatch.txt, until file $1 has marker $2.
cd /data/local/tmp/mali-g2; F=/sys/devices/system/cpu/cpufreq; G=/sys/class/devfreq/gpufreq_core
until grep -q "$2" "$1" 2> /dev/null; do
  echo "$(date +%T) $(for p in 0 4 8; do echo "$(($(cat $F/policy$p/scaling_cur_freq) / 1000))/$(($(cat $F/policy$p/scaling_max_freq) / 1000))"; done | tr '\n' ' ') gpu $(($(cat $G/cur_freq) / 1000000))/$(($(cat $G/max_freq) / 1000000))"; sleep 2; done > sgtotk/capwatch.txt
