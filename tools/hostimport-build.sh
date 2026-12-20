set -e
cd /mnt/c/Users/freefrank/ownCloud/Git/mali-g2-project/tools
mkdir -p build/bin work
glslangValidator -V --vn ubostale_spv fixtures/ubostale.comp -o work/ubostale.h >/dev/null
CC=/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang
$CC -std=c11 -Wall -Wextra -Werror -O2 -Ireferences/malibridge/third_party/Vulkan-Headers-1.4.341/include \
  -I../driver/include -I../driver/include/android_stub vulkan_hostimport.c -o build/bin/vulkan_hostimport -ldl
ls -la build/bin/vulkan_hostimport
