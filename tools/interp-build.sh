#!/bin/sh
# Builds tools/vulkan_interp.c with the driver's panvk_g2_interp.c, in WSL: for the tablet (build/bin/vulkan_interp) and
# for this PC (build/bin/vulkan_interp.pc, run with lavapipe: libvulkan_lvp.so).
set -e
cd /mnt/c/Users/freefrank/ownCloud/Git/mali-g2-project/tools
V=../driver/src/panfrost/vulkan
mkdir -p build/bin build/interp
for f in luma.comp flow.comp smooth.comp screen.vert blend.frag; do
  glslangValidator -V -x --target-env vulkan1.1 -o build/interp/g2_fg_${f%.*}_spv.h $V/framegen/$f > /dev/null
done
F="-std=gnu11 -Wall -Wextra -Werror -Wno-missing-field-initializers -O2 -DPANVK_G2_INTERP_STANDALONE -I. -Ibuild/interp -I$V -I../driver/include"
/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang $F \
  -I../driver/include/android_stub vulkan_interp.c $V/panvk_g2_interp.c -o build/bin/vulkan_interp -ldl -lm
PC=$(command -v clang || command -v gcc || ls /usr/lib/llvm-17/bin/clang)
$PC $F vulkan_interp.c $V/panvk_g2_interp.c -o build/bin/vulkan_interp.pc -ldl -lm
ls -la build/bin/vulkan_interp build/bin/vulkan_interp.pc
