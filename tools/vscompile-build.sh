set -e
cd /mnt/c/Users/freefrank/ownCloud/Git/mali-g2-project/tools
CC=/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang
$CC -std=c11 -Wall -Wextra -O2 -Ireferences/malibridge/third_party/Vulkan-Headers-1.4.341/include \
  -I../driver/include -I../driver/include/android_stub vulkan_vscompile.c -o build/bin/vulkan_vscompile -ldl
# fragment modules made by analysis/vsmanifest.py
for f in work/vscomp/*.frag; do glslangValidator -V --target-env vulkan1.1 $f -o ${f%.frag}.fs.spv > /dev/null || echo "bad $f"; done
ls -la build/bin/vulkan_vscompile
