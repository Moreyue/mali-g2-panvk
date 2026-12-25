set -eu
cd "$(dirname "$0")"
W=work/zs
mkdir -p "$W" build/bin
glslangValidator -V --target-env vulkan1.1 --vn zs_vert_spv fixtures/zs.vert -o "$W/vert.h" > /dev/null
glslangValidator -V --target-env vulkan1.1 -DPREPARE -DDEPTH_LAYOUT=0 --vn zs_prepare_spv fixtures/zs.frag -o "$W/prepare.h" > /dev/null
for i in 0 1 2 3; do
  glslangValidator -V --target-env vulkan1.1 -DDEPTH_LAYOUT=$i --vn zs_frag${i}_spv fixtures/zs.frag -o "$W/frag$i.h" > /dev/null
  glslangValidator -V --target-env vulkan1.1 -DDEPTH_LAYOUT=$i fixtures/zs.frag -o "$W/frag$i.spv" > /dev/null
  spirv-val --target-env vulkan1.1 "$W/frag$i.spv"
done
cat "$W/vert.h" "$W/prepare.h" "$W"/frag?.h > "$W/zs_spv.h"
CC=${CC:-/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang}
"$CC" -std=c11 -Wall -Wextra -Werror -O2 -I"$W" \
  -I../references/malibridge/third_party/Vulkan-Headers-1.4.341/include \
  -I../driver/include -I../driver/include/android_stub vulkan_zs.c -o build/bin/vulkan_zs -ldl
ls -l build/bin/vulkan_zs
