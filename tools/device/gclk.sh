#!/system/bin/sh
# The GPU's clocks, memory and L3 (MHz) and its load, twice a second, with the mean at the end. gpufreq_top only shows a nominal 238 (2.52).
# usage: sh gclk.sh <samples>
D=/sys/class/devfreq; i=0; while [ $i -lt ${1:?samples} ]; do i=$((i + 1))
  echo "$(cat $D/gpufreq_core/cur_freq) $(cat $D/ddr_devfreq/cur_freq) $(cat $D/l3_devfreq/cur_freq) $(cat $D/gpufreq_core/dynamic/util)"; sleep 0.5; done |
  awk '{printf "core %d ddr %d l3 %d util %d\n", $1 / 1e6, $2 / 1e6, $3 / 1e6, $4; for (i = 1; i <= 4; i++) s[i] += $i}
    END {printf "mean core %d ddr %d l3 %d util %d\n", s[1] / NR / 1e6, s[2] / NR / 1e6, s[3] / NR / 1e6, s[4] / NR}'
