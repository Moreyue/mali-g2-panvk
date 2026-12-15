#!/system/bin/sh
# Value check for PAN_G2_ISEL bit 19 (FLOG / FEXPF / FSQRT.f32): renders tools/fixtures/fsrun_logexp.frag
# 64x32 RGBA32F with the given driver, once with the default ISEL and once with bit 19, and writes
# the raw dumps for fsrun_logexp.py.
# usage: su -c sh logexp.sh <driver tag>   (needs bin/vulkan_fsrun, shaders/fsrun_logexp.frag.spv)
R=/data/local/tmp/mali-g2; tag=${1:?tag}; IS=debug.mesa.pan.g2.isel
cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid > /dev/null; then echo "game running, stop"; exit 3; fi
trap 'setprop $IS ""' EXIT
for v in "" 655615; do
  setprop $IS "$v"
  out=$R/logexp-$tag-${v:-def}.bin
  rm -f $out
  FSRUN_DUMP=$out ./bin/vulkan_fsrun drv/$tag/libvulkan_panfrost.so shaders/fsrun_logexp.frag.spv 64 32 2 109 2>&1 | grep -E "FSRUN_RESULT|rror" | head -3
  echo "isel=${v:-default} $(wc -c < $out) bytes"
done
