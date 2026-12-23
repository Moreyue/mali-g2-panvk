# WSL: vulkan_layer for the tablet. The table of shader variants is in vulkan_layer.c too: keep the two the same.
set -e
cd /mnt/c/Users/freefrank/ownCloud/Git/mali-g2-project/tools; mkdir -p work build/bin
out=layer_spv.h; echo '#pragma once' > $out
g() { # name file target defines...
  n=$1; f=$2; t=$3; shift 3
  glslangValidator -V --target-env $t "$@" --vn ${n}_spv fixtures/layer/$f -o work/layer_$n.h > /dev/null
  glslangValidator -V --target-env $t "$@" fixtures/layer/$f -o work/layer_$n.spv > /dev/null
  spirv-val --target-env $t work/layer_$n.spv
  grep -v '^\s*#pragma once' work/layer_$n.h | sed 's/^const uint32_t/static const uint32_t/' >> $out
}
# The extension set (ShaderViewportIndexLayerEXT) and, for a device without it, the core 1.2 one with the layer only (ShaderLayer).
g a layer.vert vulkan1.1 -DSET_LAYER
g b layer.vert vulkan1.1 -DSET_LAYER -DSET_VPI
g c layer.vert vulkan1.1 -DSET_VPI
g a12 layer.vert vulkan1.2 -DSET_LAYER
g fs layer.frag vulkan1.1
g fsd layer.frag vulkan1.1 -DREAD_LV
I="-Ireferences/malibridge/third_party/Vulkan-Headers-1.4.341/include -I../driver/include -I../driver/include/android_stub"
/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang -std=c11 -Wall -Wextra -Werror -O2 $I \
  vulkan_layer.c -o build/bin/vulkan_layer -ldl
ls -la build/bin/vulkan_layer
