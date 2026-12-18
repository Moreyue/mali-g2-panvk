#!/bin/sh
# Builds vulkan_tiles and the vertex cost shaders (fixtures/tiles_vcost.vert) into build/vcost. Run in WSL Ubuntu-26.04.
set -e
cd /mnt/c/Users/freefrank/ownCloud/Git/mali-g2-project/tools
CC=/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang
mkdir -p build/vcost
$CC -std=c11 -O2 -Ireferences/malibridge/third_party/Vulkan-Headers-1.4.341/include \
  -I../driver/include -I../driver/include/android_stub vulkan_tiles.c -o build/vcost/vulkan_tiles_vc -ldl -lm
for v in a0 a128 a256 a512 a1024 a2048 d16 d32 d64 s16 s32 s64 a512d32 a512s32; do
  python3 - $v > build/vcost/vc_$v.vert <<'P'
import re, sys
b = []
for k, n in re.findall(r'([ads])(\d+)', sys.argv[1]):
    n = int(n)
    if k == 'a': b += ['s = fma(s, vec4(0.99, 0.98, 0.97, 0.96), s.yzwx);'] * (n // 4)
    else: b += ['s += u.d[%s%d];' % ('o + ' if k == 'd' else '', 64 + i) for i in range(n)]
print(open('fixtures/tiles_vcost.vert').read().replace('//BODY', '\n   '.join(b)), end='')
P
  glslangValidator -V --target-env vulkan1.1 build/vcost/vc_$v.vert -o build/vcost/vc_$v.vert.spv > /dev/null
done
glslangValidator -V --target-env vulkan1.1 -DN=4 fixtures/tiles_vary.frag -o build/vcost/vc.frag.spv > /dev/null
for s in vert frag; do glslangValidator -V --target-env vulkan1.1 fixtures/tiles_nopersp.$s -o build/vcost/tiles_nopersp.$s.spv > /dev/null; done
ls build/vcost | wc -l
