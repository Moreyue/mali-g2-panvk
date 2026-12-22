#!/system/bin/sh
# What splitting draws into passes costs: vulkan_tiles 1280x720 with a D24S8 depth buffer, every draw an n x n box
# (MALI_G2_TILES_BOX), 128 passes of one draw (with or without the barrier between passes, later passes load) against
# one pass of 128 draws. GPU pinned at 979.2 MHz. Prints the frame median and the cost per extra pass.
# usage: su -c sh mprice.sh <tag>...   (vendor = vendor driver; tags are drv/<tag>)
R=/data/local/tmp/mali-g2; S=$R/shaders; D=/sys/class/devfreq/gpufreq_core; B=$R/bin/vulkan_tiles_mp
export LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64
N=128
omin=$(cat $D/min_freq); omax=$(cat $D/max_freq)
echo 979200000 > $D/max_freq; echo 979200000 > $D/min_freq; echo 979200000 > $D/max_freq
run() { # driver extra-env...
  d=$1; shift
  env "$@" MALI_G2_TILES_TIMING=1 MALI_G2_TILES_DEPTH_FORMAT=129 MALI_G2_TILES_REPEAT_LOAD=1 timeout 120 $B $d \
    $S/tiles_sample.comp.spv 1280 720 21 37 $S/tiles_depth.vert.spv $S/tiles.frag.spv 2>&1 |
    grep -oE 'render_median_us=[0-9.]+' | sed 's/render_median_us=//'
}
for tag in "$@"; do
  if [ $tag = vendor ]; then d=/vendor/lib64/hw/vulkan.mali.so; else d=$R/drv/$tag/libvulkan_panfrost.so; fi
  for fmt in 97 109; do
    for bx in 200:c 200:s 64:c; do
      n=${bx%%:*}; sp=; [ ${bx#*:} = s ] && sp=MALI_G2_TILES_BOX_SPREAD=1
      for round in 1 2; do
        m=$(run $d MALI_G2_TILES_RT_FORMAT=$fmt MALI_G2_TILES_BOX=$n $sp MALI_G2_TILES_PASSES=1 MALI_G2_TILES_DRAWS=$((N - 1)))
        s=$(run $d MALI_G2_TILES_RT_FORMAT=$fmt MALI_G2_TILES_BOX=$n $sp MALI_G2_TILES_PASSES=$N)
        nb=$(run $d MALI_G2_TILES_RT_FORMAT=$fmt MALI_G2_TILES_BOX=$n $sp MALI_G2_TILES_PASSES=$N MALI_G2_TILES_NO_BARRIER=1)
        echo "$tag fmt=$fmt box=$bx r=$round merged_us=${m:-none} split_us=${s:-none} split_nobar_us=${nb:-none}" \
          "per_pass_us=$(echo "${s:-0} ${m:-0} $N" | awk '{printf "%.2f", ($1-$2)/($3-1)}')" \
          "per_pass_nobar_us=$(echo "${nb:-0} ${m:-0} $N" | awk '{printf "%.2f", ($1-$2)/($3-1)}')"
      done
    done
  done
done
echo $omax > $D/max_freq; echo $omin > $D/min_freq
