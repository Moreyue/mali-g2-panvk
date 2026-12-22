# WSL: vulkan_afbcsto for the tablet.
set -e
cd /mnt/c/Users/freefrank/ownCloud/Git/mali-g2-project/tools
W=work/afbcsto; mkdir -p $W build/bin; rm -f $W/*
g() { # name file flags
  n=$1; f=$2; shift 2
  glslangValidator -V --target-env vulkan1.1 "$@" --vn $n fixtures/afbcsto/$f -o $W/$n.h > $W/$n.log || { cat $W/$n.log; exit 1; }
  grep -v '^\s*#pragma once' $W/$n.h | sed 's/^const uint32_t/static const uint32_t/' >> $W/afbcsto_spv.h
}
g sp_rect rect.vert; g sp_draw draw.frag; g sp_draw_u draw.frag -DUINT; g sp_draw_store draw.frag -DSTORE
g sp_store store.comp; g sp_store2 store.comp -DTWO; g sp_read read.comp; g sp_read_u read.comp -DUINT
I="-I$W -Ireferences/malibridge/third_party/Vulkan-Headers-1.4.341/include -I../driver/include -I../driver/include/android_stub"
/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang -std=c11 -Wall -Wextra -Werror -O2 $I \
  vulkan_afbcsto.c -o build/bin/vulkan_afbcsto -ldl
ls -la build/bin/vulkan_afbcsto
