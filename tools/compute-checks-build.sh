#!/bin/sh
# Build the Android compute checks from the repository root under Linux/WSL.
set -eu
out=${1:?output zip path required}
case $out in /*) ;; *) out=$PWD/$out ;; esac
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
mkdir "$stage/half"
install -m 755 tools/build/bin/vulkan_csrun "$stage/"
cp tools/device/compute_checks.sh "$stage/"
for test in incoming_const branch_load wls_base spill_keep spill_loop shadd_base grid_reuse spill_compact; do
   cp "tools/device/${test}_check.sh" "$stage/"
done
for source in tools/shaders/incoming_const.comp tools/shaders/branch_load.comp tools/shaders/grid_reuse.comp \
              tools/shaders/wls_base.comp tools/shaders/spill_loop.comp tools/fixtures/shadd_base.comp; do
   name=$(basename "$source" .comp)
   glslangValidator -V --target-env vulkan1.1 "$source" -o "$stage/$name.spv"
done
glslangValidator -V --target-env vulkan1.1 -DWORDS=62 tools/shaders/spill_pressure.comp -o "$stage/62.spv"
glslangValidator -V --target-env vulkan1.1 -DSPILL_RELOAD=1 -DWORDS=84 tools/shaders/spill_pressure.comp -o "$stage/84.spv"
for n in 62 84; do
   spirv-opt --target-env=vulkan1.1 -O --loop-unroll -O "$stage/$n.spv" -o "$stage/$n.spv"
done
glslangValidator -V -DSPILL_BRANCH=1 -DWORDS=75 tools/shaders/spill_pressure.comp -o "$stage/75.spv"
for n in 64 80 96; do
   glslangValidator -V -DSPILL_BRANCH=1 -DWORDS="$n" tools/shaders/spill_pressure.comp -o "$stage/$n.spv"
   glslangValidator -V -DSPILL_HALF=1 -DWORDS="$n" tools/shaders/spill_pressure.comp -o "$stage/half/$n.spv"
done
cd "$stage"
for file in *.spv half/*.spv; do
   spirv-val --target-env vulkan1.1 "$file"
done
sha256sum vulkan_csrun *.sh *.spv half/*.spv > SHA256SUMS
python3 -m zipfile -c "$out" SHA256SUMS vulkan_csrun *.sh *.spv half
sha256sum "$out"
