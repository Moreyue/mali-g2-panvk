# fslat.sh <Android lib>: fragment shaders without varyings, image with latency scheduling off and on
# run in /data/local/tmp/mali-g2; the shaders of fslat/ are tools/fixtures/fsrun_*.frag, vs16.vspv is fsrun_vary16.vert
R=/data/local/tmp/mali-g2; cd $R; L=$1; export LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64
export PANVK_G2_IND_FAU=1 PAN_G2_QUAD_CLPER=7 PANVK_KBASE_GROUP_PRIORITY=2
n=0; same=0; bad=0; skip=0
for f in lorspv/*.spv shaders/*.frag.spv fslat/*.spv spv86/*.frag; do
  [ -f $f ] || continue; case $f in spv86/*) export FSRUN_VS=fslat/vs16.vspv ;; *) unset FSRUN_VS ;; esac
  a=$(PAN_G2_LATENCY=32 timeout 20 bin/vulkan_fsrun $L $f 256 256 2 2>&1 | grep -oE "hash=[0-9a-f]+" | tail -1)
  b=$(PAN_G2_LATENCY=96 timeout 20 bin/vulkan_fsrun $L $f 256 256 2 2>&1 | grep -oE "hash=[0-9a-f]+" | tail -1)
  n=$((n+1)); if [ -z "$a" ]; then skip=$((skip+1)); elif [ "$a" = "$b" ]; then same=$((same+1)); else bad=$((bad+1)); echo "DIFF $f $a $b"; fi
done
echo "FSLAT n=$n same=$same diff=$bad skipped=$skip"
