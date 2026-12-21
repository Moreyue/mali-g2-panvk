#!/system/bin/sh
# Compressed texture round trip on vulkan_tiles (compute only): upload in one copy or four parts, optional image to
# image copy, sampling in a compute shader and image to buffer read-back, for BC1 / BC3 / BC7 and ASTC 4x4, 5x5, 6x6,
# 8x6, 8x8, 10x10, 12x12, at 1920x1308 and 333x217 (partial blocks), and at mip 2 / layer 2. Then one diagnostic run
# per ASTC size to print the modifier the driver chose. Env A="VAR=x ..." is added to every run.
# usage: su -c sh astccheck.sh <tag> [test binary name in bin/]
R=/data/local/tmp/mali-g2; S=$R/shaders
export LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64
tag=$1; bin=${2:-vulkan_tiles}; d=$R/drv/$tag/libvulkan_panfrost.so
pass=0; fail=0; skip=0
for fmt in 131 137 145 157 161 165 169 171 179 183; do
  for v in X=0 MALI_G2_TILES_SPLIT_UPLOAD=1 MALI_G2_TILES_IMAGE_COPY=1 MALI_G2_TILES_IMAGE_COPY=1,MALI_G2_TILES_SPLIT_UPLOAD=1 \
           MALI_G2_TILES_MIP=2,MALI_G2_TILES_LAYER=2 MALI_G2_TILES_MIP=2,MALI_G2_TILES_LAYER=2,MALI_G2_TILES_IMAGE_COPY=1; do
    for sz in 1920x1308 333x217; do
      out=$(env $A $(echo $v | tr ',' ' ') timeout 60 $R/bin/$bin $d $S/tiles_sample.comp.spv ${sz%x*} ${sz#*x} 3 $fmt 2>&1); rc=$?
      if echo "$out" | grep -q TILES_PASS; then pass=$((pass+1))
      elif [ $rc = 2 ]; then skip=$((skip+1)); echo "skip fmt=$fmt $v $sz"
      else fail=$((fail+1)); echo "FAIL fmt=$fmt $v $sz rc=$rc $(echo "$out" | grep -E 'MISMATCH|TILES_FAIL' | head -2 | tr '\n' ' ')"; fi
    done
  done
done
echo "$tag $A: pass=$pass fail=$fail skip=$skip"
EV=$R/astc-ev.log; : > $EV; chmod 666 $EV
for fmt in 131 157 161 165 169 171 179 183; do
  env $A PANVK_G2_DIAGNOSTICS=1 PANVK_G2_TRACE_FILE=$EV timeout 60 $R/bin/$bin $d $S/tiles_sample.comp.spv 333 217 1 $fmt > /dev/null 2>&1
done
grep -o 'image fmt=[0-9]* .* mod=[0-9a-fx]*' $EV | awk '{print $2, $NF}' | sort | uniq -c | tr '\n' ';'; echo
rm -f $EV
