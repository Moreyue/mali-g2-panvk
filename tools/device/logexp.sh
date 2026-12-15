#!/system/bin/sh
# Value check for PAN_G2_ISEL bit 19 (FLOG / FEXPF / FSQRT.f32): renders tools/fixtures/fsrun_logexp.frag
# 64x32 RGBA32F with the given driver, once with the default ISEL and once with bit 19 off, and writes
# the raw dumps for fsrun_logexp.py. "vendor" renders once with /vendor/lib64/hw/vulkan.mali.so.
# Fetch the dumps with adb exec-out (adb shell cat turns \n into \r\n).
# usage: su -c sh logexp.sh <driver tag|vendor>   (needs bin/vulkan_fsrun, shaders/fsrun_logexp.frag.spv)
R=/data/local/tmp/mali-g2; tag=${1:?tag}; IS=debug.mesa.pan.g2.isel
cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid > /dev/null; then echo "game running, stop"; exit 3; fi
if [ $tag = vendor ]; then
  export LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64
  out=$R/logexp-vendor.bin; rm -f $out
  FSRUN_DUMP=$out ./bin/vulkan_fsrun /vendor/lib64/hw/vulkan.mali.so shaders/fsrun_logexp.frag.spv 64 32 2 109 2>&1 | grep -E "FSRUN_RESULT|rror" | head -3
  echo "vendor $(wc -c < $out) bytes"; exit 0
fi
trap 'setprop $IS ""' EXIT
for v in "" 131327; do   # default (bit 19 on since exp192) and bit 19 off
  setprop $IS "$v"
  out=$R/logexp-$tag-${v:-def}.bin
  rm -f $out
  FSRUN_DUMP=$out ./bin/vulkan_fsrun drv/$tag/libvulkan_panfrost.so shaders/fsrun_logexp.frag.spv 64 32 2 109 2>&1 | grep -E "FSRUN_RESULT|rror" | head -3
  echo "isel=${v:-default} $(wc -c < $out) bytes"
done
