#!/system/bin/sh
# How fast each BC format is sampled, against RGBA8, on the vendor driver and on ours: vulkan_fsrun with
# fsrun_bcrate.frag (8 bilinear lookups per pixel, 1920x1280 RGBA8 target), a 64x64 texture (in the texture cache) and a
# 1920x1280 one (not). GPU pinned at 979.2 MHz. ps = picoseconds per lookup, hash = the image, equal between the drivers
# when both decode the format the same way.   usage: su -c sh bcrate.sh <tag>...   (vendor = vendor driver)
R=/data/local/tmp/mali-g2; D=/sys/class/devfreq/gpufreq_core; cd $R
export LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64
omin=$(cat $D/min_freq); omax=$(cat $D/max_freq)
restore() { echo $omax > $D/max_freq; echo $omin > $D/min_freq; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
echo 979200000 > $D/max_freq; echo 979200000 > $D/min_freq; echo 979200000 > $D/max_freq
for size in 64x64 1920x1280; do for f in 37:RGBA8 131:BC1 135:BC2 137:BC3 139:BC4 141:BC5 143:BC6H 145:BC7; do
  l="$size ${f#*:}"
  for tag in "$@"; do
    if [ $tag = vendor ]; then d=/vendor/lib64/hw/vulkan.mali.so; else d=$R/drv/$tag/libvulkan_panfrost.so; fi
    for r in 1 2; do
      o=$(FSRUN_TEX_SIZE=$size FSRUN_TEX_FORMAT_b0=${f%%:*} FSRUN_PASSES=4 timeout 60 bin/vulkan_fsrun_bc $d \
        shaders/fsrun_bcrate.frag.spv 1920 1280 60 37 2> /dev/null | grep FSRUN_RESULT)
      us=$(echo "$o" | grep -o 'frame_us=[0-9.]*' | cut -d= -f2); h=$(echo "$o" | grep -o 'hash=[0-9a-f]*' | cut -d= -f2)
      l="$l | $tag $(echo "${us:-0}" | awk '{printf "%.1f ps", $1 * 1e6 / (4 * 1920 * 1280 * 8)}') $(echo $h | cut -c1-8)"
    done
  done
  echo "$l"
done; done
