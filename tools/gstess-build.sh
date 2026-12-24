# WSL: vulkan_gstess for the tablet.
set -e
cd /mnt/c/Users/freefrank/ownCloud/Git/mali-g2-project/tools
W=work/gstess; mkdir -p $W build/bin; echo '#pragma once' > $W/gstess_spv.h
for d in VS FS TCS_TRI TCS_QUAD TCS_LINE TES_TRI TES_QUAD TES_LINE TES_TPT TES_QPT GS_STRIP GS_DYNAMIC GS_STORE GS_ADJ; do
  case $d in VS) s=vert ;; FS) s=frag ;; TCS*) s=tesc ;; TES*) s=tese ;; *) s=geom ;; esac
  n=$(echo $d | tr A-Z a-z)
  glslangValidator -V --target-env vulkan1.2 -S $s -D$d --vn ${n}_spv -o $W/$n.h fixtures/gstess/gstess.glsl > $W/$n.log || { cat $W/$n.log; exit 1; }
  grep -v '^\s*#pragma once' $W/$n.h | sed 's/^const uint32_t/static const uint32_t/' >> $W/gstess_spv.h
done
CC=/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang
$CC -std=c11 -Wall -Wextra -Werror -O2 -I$W -Ireferences/malibridge/third_party/Vulkan-Headers-1.4.341/include \
  -I../driver/include -I../driver/include/android_stub vulkan_gstess.c -o build/bin/vulkan_gstess -ldl
ls -la build/bin/vulkan_gstess
