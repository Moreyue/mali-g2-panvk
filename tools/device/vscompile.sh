#!/system/bin/sh
# Compiles every vertex module of work/vscomp with one driver (nothing runs on the GPU) and keeps the pipeline caches.
# Expects /data/local/tmp/mali-g2/vscomp/{*.spv,*.fs.spv,*.txt}. usage: su -c sh vscompile.sh <driver tag|vendor>
R=/data/local/tmp/mali-g2; cd $R/vscomp || exit 1; tag=${1:?tag}
L=$R/drv/$tag/libvulkan_panfrost.so; [ $tag = vendor ] && L=/vendor/lib64/hw/vulkan.mali.so
export LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64 MESA_SHADER_CACHE_DISABLE=true
mkdir -p out-$tag; ok=0; bad=0
for t in 0-*.txt; do
  b=${t%.txt}
  if timeout 60 $R/bin/vulkan_vscompile $L $b.spv $b.fs.spv $t out-$tag/$b.bin > out-$tag/$b.log 2>&1; then ok=$((ok+1)); else bad=$((bad+1)); echo "$b: $(tail -1 out-$tag/$b.log | cut -c1-120)"; fi
done
echo "$tag ok=$ok failed=$bad"
