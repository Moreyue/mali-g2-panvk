set -e
cd /mnt/c/Users/freefrank/ownCloud/Git/mali-g2-project/tools
mkdir -p work build/bin
out=oq_spv.h; echo '#pragma once' > $out
g() { # name file defines...
  n=$1; f=$2; shift 2
  glslangValidator -V --target-env vulkan1.1 "$@" --vn ${n}_spv fixtures/oq/$f -o work/oq_$n.h > /dev/null
  grep -v '^\s*#pragma once' work/oq_$n.h | sed 's/^const uint32_t/static const uint32_t/' >> $out
}
g vs oq.vert; g vs_vb oq.vert -DVB; g fs oq.frag; g fs_slow oq.frag -DSLOW; g fs_store oq.frag -DSTORE
CC=/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang
$CC -std=c11 -Wall -Wextra -Werror -O2 -Ireferences/malibridge/third_party/Vulkan-Headers-1.4.341/include \
  -I../driver/include -I../driver/include/android_stub vulkan_oq.c -o build/bin/vulkan_oq -ldl
ls -la build/bin/vulkan_oq
