set -e
cd /mnt/c/Users/freefrank/ownCloud/Git/mali-g2-project/tools
mkdir -p build/bin
for ndk in /opt/android-ndk-r29 $HOME/Android/Sdk/ndk/*; do
  CC=$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang
  [ -x "$CC" ] && break
done
$CC -std=c11 -Wall -Wextra -Werror -O2 \
  -I../driver/include -I../driver/include/android_stub vulkan_optflow.c -o build/bin/vulkan_optflow -ldl -lm
ls -la build/bin/vulkan_optflow
