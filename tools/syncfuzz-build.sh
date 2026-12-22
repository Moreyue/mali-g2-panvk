# WSL: vulkan_syncfuzz for the tablet (and, with HOST=1, one without a driver for this machine: "syncfuzz-host - <seed> <n>").
set -e
cd /mnt/c/Users/freefrank/ownCloud/Git/mali-g2-project/tools
W=work/syncfuzz; mkdir -p $W build/bin; rm -f $W/*
g() { # kind file src dst pos
  n=s$1_$3_$4_$5
  glslangValidator -V --target-env vulkan1.1 -DSRC=$3 -DDST=$4 -DPOS=$5 --vn $n fixtures/syncfuzz/$2 -o $W/$n.h > $W/$n.log || { cat $W/$n.log; exit 1; }
  grep -v '^\s*#pragma once' $W/$n.h | sed 's/^const uint32_t/static const uint32_t/' >> $W/code.h
  echo "   {$1, $3, $4, $5, $n, sizeof($n)}," >> $W/table.h
}
for s in 0 1 2 3 4 5 6 10 11; do for d in 0 1 2; do [ $s$d = 00 ] || g 0 fuzz.comp $s $d 0; done; done
for s in 0 1 2 3 4 5 6 7 8 11; do for d in 0 1; do g 1 fuzz.vert $s $d 0; [ $s = 0 ] || g 1 fuzz.vert $s $d 1; done; done
for s in 0 1 2 3 4 5 6 9 11; do for d in 0 1; do g 2 fuzz.frag $s $d 0; g 2 fuzz.frag $s $d 1; done; done
{ cat $W/code.h; echo 'static const Spv spvs[] = {'; cat $W/table.h; echo '};'; } > $W/syncfuzz_spv.h
I="-I$W -Ireferences/malibridge/third_party/Vulkan-Headers-1.4.341/include -I../driver/include -I../driver/include/android_stub"
CC=/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang
$CC -std=c11 -Wall -Wextra -Werror -O2 $I vulkan_syncfuzz.c -o build/bin/vulkan_syncfuzz -ldl
[ -z "$HOST" ] || cc -std=gnu11 -Wall -g -fsanitize=address,undefined $I vulkan_syncfuzz.c -o $W/syncfuzz-host -ldl
ls -la build/bin/vulkan_syncfuzz
