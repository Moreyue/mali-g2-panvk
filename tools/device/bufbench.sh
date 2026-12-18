#!/system/bin/sh
# vulkan_bufbench with the GPU pinned at 979.2 MHz. usage: su -c sh bufbench.sh <tag[:ENV=v...]>...
# (vendor = vendor driver). Two rounds, robustBufferAccess 1 and 0.
R=/data/local/tmp/mali-g2; D=/sys/class/devfreq/gpufreq_core
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid > /dev/null; then echo "game running, stop"; exit 3; fi
export LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64
omin=$(cat $D/min_freq); omax=$(cat $D/max_freq)
trap 'echo $omax > $D/max_freq; echo $omin > $D/min_freq; echo "gpu $(cat $D/max_freq) $(cat $D/min_freq)"' EXIT
echo 979200000 > $D/max_freq; echo 979200000 > $D/min_freq; echo 979200000 > $D/max_freq
for k in 1 2; do for spec in "$@"; do
  tag=${spec%%:*}; envs=; [ "$spec" != "$tag" ] && envs=$(echo ${spec#*:} | tr ':' ' ')
  if [ $tag = vendor ]; then d=/vendor/lib64/hw/vulkan.mali.so; else d=$R/drv/$tag/libvulkan_panfrost.so; fi
  for rb in 1 0; do
    env $envs timeout 60 $R/bin/vulkan_bufbench $d $rb 1024 2>&1 | grep -aE "BUFBENCH|fail|rror" |
      while read -r l; do echo "$k $spec $l"; done
  done
done; done
echo "dmesg $(dmesg | grep -cE 'mali.*(fault|FATAL)')"
