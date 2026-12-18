#!/system/bin/sh
# Buffer bounds (vulkan_robust) on one driver. usage: sh robust.sh <driver.so> [UBO_PUSH value]
R=/data/local/tmp/mali-g2
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid > /dev/null; then echo "game running, stop"; exit 3; fi
[ -n "$2" ] && setprop debug.mesa.pan.g2.ubo.push $2
export LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64
for a in "100 0 0" "100 1 0" "96 0 0" "64 1 16" "4 0 0" "1024 0 0" "100 0 0x3ffffff0" "100 0 0x20000000"; do
  echo "# $a"; timeout 30 $R/bin/vulkan_robust $1 $a 2>&1
done
setprop debug.mesa.pan.g2.ubo.push ""
