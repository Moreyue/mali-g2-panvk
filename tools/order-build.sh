set -e
cd /mnt/c/Users/freefrank/ownCloud/Git/mali-g2-project/tools
mkdir -p build/bin work
glslangValidator -V --vn order_delay_spv fixtures/acquire_delay.comp -o work/order_a.h > /dev/null
glslangValidator -V --target-env vulkan1.1 --vn order_vs_spv fixtures/order_view.vert -o work/order_b.h > /dev/null
glslangValidator -V --target-env vulkan1.1 --vn order_fs_spv fixtures/order_view.frag -o work/order_c.h > /dev/null
glslangValidator -V --target-env vulkan1.1 fixtures/order_view.vert -o work/order_view.vs.spv > /dev/null
glslangValidator -V --target-env vulkan1.1 fixtures/order_view.frag -o work/order_view.fs.spv > /dev/null
cat work/order_a.h work/order_b.h work/order_c.h > work/order_spv.h; rm -f work/order_a.h work/order_b.h work/order_c.h
CC=/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang
I="-Ireferences/malibridge/third_party/Vulkan-Headers-1.4.341/include -I../driver/include -I../driver/include/android_stub"
$CC -std=c11 -Wall -Wextra -Werror -O2 $I vulkan_order.c -o build/bin/vulkan_order -ldl
$CC -std=c11 -Wall -Wextra -O2 $I vulkan_vscompile.c -o build/bin/vulkan_vscompile -ldl
ls -la build/bin/vulkan_order build/bin/vulkan_vscompile
