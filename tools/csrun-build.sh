# vulkan_csrun for the tablet: wsl -d Ubuntu-26.04 -u root -- sh tools/csrun-build.sh
set -e
cd /mnt/c/Users/freefrank/ownCloud/Git/mali-g2-project/tools
CC=/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang
mkdir -p build/bin
$CC -std=c11 -Wall -Wextra -Werror -O2 -Ireferences/malibridge/third_party/Vulkan-Headers-1.4.341/include \
  -I../driver/include -I../driver/include/android_stub vulkan_csrun.c -o build/bin/vulkan_csrun -ldl
ls -la build/bin/vulkan_csrun
