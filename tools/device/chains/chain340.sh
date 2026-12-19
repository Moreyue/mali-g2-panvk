#!/system/bin/sh
# chain340: what the vendor driver's hardware optical flow costs (VK_ARM_data_graph_optical_flow), and whether its
# vectors are right. No game, nothing installed or changed but the clocks while a step runs. usage: sh chain340.sh
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c340; B=$R/bin/vulkan_optflow; V=/vendor/lib64/hw/vulkan.mali.so
G=/sys/class/devfreq/gpufreq_core; DD=/sys/class/devfreq/ddr_devfreq
cd $R; mkdir -p $C
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid > /dev/null; then echo "game running, stop"; echo CHAIN340_DONE; exit 3; fi
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN340_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime); lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() { for p in $(pidof vulkan_optflow); do kill -9 $p; done; pkill -f pinfreq.sh
  echo $hi > $G/max_freq; echo $lo > $G/min_freq; echo 9600000000 > $DD/max_freq; echo 836000000 > $DD/min_freq
  echo "ddr $(cat $DD/min_freq) $(cat $DD/max_freq) gpu $(cat $G/max_freq) $(cat $G/min_freq)"; echo "dmesg $(faults)"; echo CHAIN340_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
input keyevent KEYCODE_WAKEUP # before the next line: with these libraries input never returns
export LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64
o() { timeout 60 $B $V "$@" 2>&1 | grep -E "^FLOW|failed|missing|no " | cut -c1-260; [ "$(faults)" = 0 ] || { echo "fault after $*"; exit 5; }; }
echo "== first"; o 256 256 r8 8 3 1
timeout 20 $B $V 1920 1080 r8 4 3 1 2>&1 | grep SESSION
for f in gov 979200000 493440000; do
  echo "== $f"
  if [ $f != gov ]; then sh $R/pinfreq.sh $f 75 > /dev/null 2>&1 & sh $R/pinfreq.sh 2750000000 75 0 $DD > /dev/null 2>&1 & sleep 2; fi
  for s in "1600 896" "1920 1080" "3408 2272"; do
    for g in 8 4; do for l in 3 2 1; do o $s r8 $g $l 60; done; done
  done
  o 1600 896 rgba8 4 3 60; o 1600 896 rgba8 1 3 60
  wait
done
echo "== large motion"
o 1600 896 r8 4 3 60 48 -20; o 1600 896 r8 4 1 60 48 -20; o 1600 896 r8 4 3 60 3 1
