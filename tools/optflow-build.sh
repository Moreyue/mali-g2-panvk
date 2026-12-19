set -e
cd /mnt/c/Users/freefrank/ownCloud/Git/mali-g2-project/tools
mkdir -p build/bin
CC=/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang
$CC -std=c11 -Wall -Wextra -Werror -O2 \
  -I../driver/include -I../driver/include/android_stub vulkan_optflow.c -o build/bin/vulkan_optflow -ldl -lm
ls -la build/bin/vulkan_optflow
