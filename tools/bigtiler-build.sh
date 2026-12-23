# WSL: vulkan_bigtiler for the tablet.
set -e
cd /mnt/c/Users/freefrank/ownCloud/Git/mali-g2-project/tools; mkdir -p work build/bin
out=bigtiler_spv.h; echo '#pragma once' > $out
for s in a.vert a.frag b.vert b.frag; do
  n=$(echo $s | tr . _)
  glslangValidator -V --target-env vulkan1.1 --vn ${n}_spv fixtures/bigtiler/$s -o work/bigtiler_$n.h > /dev/null
  grep -v '^\s*#pragma once' work/bigtiler_$n.h | sed 's/^const uint32_t/static const uint32_t/' >> $out
done
I="-Ireferences/malibridge/third_party/Vulkan-Headers-1.4.341/include -I../driver/include -I../driver/include/android_stub"
/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang -std=c11 -Wall -Wextra -Werror -O2 $I \
  vulkan_bigtiler.c -o build/bin/vulkan_bigtiler -ldl
ls -la build/bin/vulkan_bigtiler
