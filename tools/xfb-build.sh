# WSL: vulkan_xfb for the tablet.
set -e
cd /mnt/c/Users/freefrank/ownCloud/Git/mali-g2-project/tools
W=work/xfbt; mkdir -p $W build/bin; echo '#pragma once' > $W/xfb_spv.h
for d in VSX=0 VSX=1 VS FS TCS TES=0 TES=1 TES=2 TES=3 TESG GS_STATIC GS_DYNAMIC GS_LINES GS_STREAMS; do
  case $d in VS*) s=vert ;; FS) s=frag ;; TCS) s=tesc ;; TES*) s=tese ;; *) s=geom ;; esac
  n=$(echo $d | tr -d = | tr A-Z a-z)
  glslangValidator -V --target-env vulkan1.2 -S $s -D$d --vn ${n}_spv -o $W/$n.h fixtures/xfb/xfb.glsl > $W/$n.log || { cat $W/$n.log; exit 1; }
  grep -v '^\s*#pragma once' $W/$n.h | sed 's/^const uint32_t/static const uint32_t/' >> $W/xfb_spv.h
done
CC=/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang
$CC -std=c11 -Wall -Wextra -Werror -O2 -I$W -Ireferences/malibridge/third_party/Vulkan-Headers-1.4.341/include \
  -I../driver/include -I../driver/include/android_stub vulkan_xfb.c -o build/bin/vulkan_xfb -ldl
ls -la build/bin/vulkan_xfb
