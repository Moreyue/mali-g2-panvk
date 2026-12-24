# WSL: vulkan_vinput for the tablet. The table of vertex shaders is in vulkan_vinput.c too: keep the two the same.
set -e
cd /mnt/c/Users/freefrank/ownCloud/Git/mali-g2-project/tools; mkdir -p work build/bin
out=vinput_spv.h; echo '#pragma once' > $out
g() { # name file attributes words defines...
  n=$1; f=$2; a=$3; w=$4; shift 4
  glslangValidator -V --target-env vulkan1.1 "-DATTRS=$a" "-DWORDS=$w" "$@" --vn ${n}_spv fixtures/vinput/$f -o work/vinput_$n.h > /dev/null
  grep -v '^\s*#pragma once' work/vinput_$n.h | sed 's/^const uint32_t/static const uint32_t/' >> $out
}
g fs vinput.frag "" ""
g v0 vinput.vert "X(0)" "W(0) W(1)"
g v1 vinput.vert "X(0) X(1) X(2)" "W(0) W(2) W(4) W(5)" -DUBO
g v2 vinput.vert "X(3) X(16)" "W(30)" -DUBO
g v3 vinput.vert "X(17) X(31)" "W(1) W(2) W(3) W(8) W(9) W(20)" -DDYN
g v4 vinput.vert "X(5) X(15) X(16) X(30)" "W(6) W(7) W(12)" -DUBO -DDYN
g v5 vinput.vert "X(0) X(1) X(2) X(3) X(4) X(5) X(6) X(7)" "" -DUBO
g v6 vinput.vert "" "W(3) W(29)" -DUBO
g v7 vinput.vert "X(2) X(9)" "W(0)"
g v8 vinput.vert "" "$(for i in $(seq 0 30); do printf 'W(%d) ' $i; done)" -DUBO -DDYN
I="-Ireferences/malibridge/third_party/Vulkan-Headers-1.4.341/include -I../driver/include -I../driver/include/android_stub"
/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang -std=c11 -Wall -Wextra -Werror -O2 $I \
  vulkan_vinput.c -o build/bin/vulkan_vinput -ldl
ls -la build/bin/vulkan_vinput
