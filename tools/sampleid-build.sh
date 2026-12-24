# WSL: vulkan_sampleid for the tablet.
set -e
cd /mnt/c/Users/freefrank/ownCloud/Git/mali-g2-project/tools
W=work/sampleidt; mkdir -p $W build/bin; echo '#pragma once' > $W/sampleid_spv.h
for d in VS FS=0 FS=1 FS=2 FS=3 FS=4 FS=5 CS; do
  case $d in VS*) s=vert ;; FS*) s=frag ;; *) s=comp ;; esac
  n=$(echo $d | tr -d = | tr A-Z a-z)
  glslangValidator -V --target-env vulkan1.2 -S $s -D$d --vn ${n}_spv -o $W/$n.h fixtures/sampleid/sampleid.glsl > $W/$n.log || { cat $W/$n.log; exit 1; }
  grep -v '^\s*#pragma once' $W/$n.h | sed 's/^const uint32_t/static const uint32_t/' >> $W/sampleid_spv.h
done
CC=/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang
$CC -std=c11 -Wall -Wextra -Werror -O2 -I$W -Ireferences/malibridge/third_party/Vulkan-Headers-1.4.341/include \
  -I../driver/include -I../driver/include/android_stub vulkan_sampleid.c -o build/bin/vulkan_sampleid -ldl
ls -la build/bin/vulkan_sampleid
