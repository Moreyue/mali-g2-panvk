set -e
cd /mnt/c/Users/freefrank/ownCloud/Git/mali-g2-project/tools
glslangValidator -V --vn unatt_vert_spv fixtures/unatt_rect.vert -o work/unatt_vert.h >/dev/null
glslangValidator -V --vn unatt_fill_spv fixtures/unatt_fill.frag -o work/unatt_fill.h >/dev/null
glslangValidator -V --vn unatt_a_spv fixtures/unatt_a.frag -o work/unatt_a.h >/dev/null
glslangValidator -V --vn unatt_ab_spv fixtures/unatt_ab.frag -o work/unatt_ab.h >/dev/null
cat work/unatt_vert.h work/unatt_fill.h work/unatt_a.h work/unatt_ab.h > unatt_spv.h
CC=/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang
$CC -std=c11 -Wall -Wextra -Werror -O2 -Ireferences/malibridge/third_party/Vulkan-Headers-1.4.341/include \
  -I../driver/include -I../driver/include/android_stub vulkan_unatt.c -o build/bin/vulkan_unatt -ldl
ls -la build/bin/vulkan_unatt
