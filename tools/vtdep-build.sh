set -e
cd /mnt/c/Users/freefrank/ownCloud/Git/mali-g2-project/tools
mkdir -p work build/bin
out=vtdep_spv.h; echo '#pragma once' > $out
g() { # name file defines...
  n=$1; f=$2; shift 2
  glslangValidator -V --target-env vulkan1.1 "$@" --vn ${n}_spv fixtures/vtdep/$f -o work/vtdep_$n.h > /dev/null
  grep -v '^\s*#pragma once' work/vtdep_$n.h | sed 's/^const uint32_t/static const uint32_t/' >> $out
}
g comp write.comp; g comp_y write.comp -DTO_Y; g comp_chain write.comp -DCHAIN; g comp_tex write.comp -DTEX; g comp_load write.comp -DLOAD
g comp_from_tex write.comp -DFROM_TEX
g wfrag write.frag; g wfrag_chain write.frag -DCHAIN
g vs_vb use.vert -DMODE=0; g vs_index use.vert -DMODE=1; g vs_ubo use.vert -DMODE=3; g vs_ssbo use.vert -DMODE=4
g vs_tex use.vert -DMODE=8; g vs_plain use.vert -DMODE=5; g vs_store use.vert -DMODE=6; g vs_chain use.vert -DMODE=7
g vs_slow_store use.vert -DMODE=12; g vs_slow_load use.vert -DMODE=13
g vs_bda use.vert -DMODE=9; g vs_bdau use.vert -DMODE=10; g vs_host use.vert -DMODE=11; g fs_host use.frag -DSLOW_HOST
g fs use.frag; g fs_ubo use.frag -DFS_UBO; g fs_slow use.frag -DSLOW_READ; g fs_load use.frag -DLOAD; g fs_value use.frag -DVALUE; g fs_from_tex use.frag -DFROM_TEX; g fs_from_tex_slow use.frag -DFROM_TEX -DSLOW
CC=/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang
$CC -std=c11 -Wall -Wextra -Werror -O2 -Ireferences/malibridge/third_party/Vulkan-Headers-1.4.341/include \
  -I../driver/include -I../driver/include/android_stub vulkan_vtdep.c -o build/bin/vulkan_vtdep -ldl
ls -la build/bin/vulkan_vtdep
