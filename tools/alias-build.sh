# WSL: vulkan_alias for the tablet.
set -e
cd /mnt/c/Users/freefrank/ownCloud/Git/mali-g2-project/tools; mkdir -p build/bin
I="-Ireferences/malibridge/third_party/Vulkan-Headers-1.4.341/include -I../driver/include -I../driver/include/android_stub"
/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang -std=c11 -Wall -Wextra -Werror -O2 $I \
  vulkan_alias.c -o build/bin/vulkan_alias -ldl
ls -la build/bin/vulkan_alias
