#!/system/bin/sh
# Value check for PAN_G2_ISEL bit 20 (TEX_DUAL): renders tools/fixtures/fsrun_tx_dual{,2}.frag 64x32
# RGBA32F with the given driver, with the default ISEL and with bit 20 added, and with the vendor
# driver, then prints the md5 of each dump (the two panvk ones must match; vendor for reference).
# usage: su -c sh txdual.sh <driver tag>   (needs bin/vulkan_fsrun, shaders/fsrun_tx_dual{,2}.frag.spv)
R=/data/local/tmp/mali-g2; tag=${1:?tag}; IS=debug.mesa.pan.g2.isel
cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid > /dev/null; then echo "game running, stop"; exit 3; fi
trap 'setprop $IS ""' EXIT
for k in "" 2; do
S=shaders/fsrun_tx_dual$k.frag.spv
for v in "" 1704191; do   # default, and default plus bit 20
  setprop $IS "$v"
  out=$R/txdual$k-$tag-${v:-def}.bin; rm -f $out
  BIFROST_MESA_DEBUG=shaderdb FSRUN_DUMP=$out ./bin/vulkan_fsrun drv/$tag/libvulkan_panfrost.so $S 64 32 2 109 2>&1 | grep -E "FSRUN_RESULT|rror|FRAGMENT.*instrs" | cut -c1-160 | head -4
  echo "$k isel=${v:-default} $(md5sum < $out | cut -c1-32) $(wc -c < $out)"
done
setprop $IS ""
out=$R/txdual$k-vendor.bin; rm -f $out
LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64 FSRUN_DUMP=$out ./bin/vulkan_fsrun /vendor/lib64/hw/vulkan.mali.so $S 64 32 2 109 2>&1 | grep -E "FSRUN_RESULT|rror" | head -3
echo "$k vendor $(md5sum < $out | cut -c1-32) $(wc -c < $out)"
done
