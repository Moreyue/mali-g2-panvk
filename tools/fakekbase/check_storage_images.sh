#!/bin/sh
# Check the storage-image dependency boundary without submitting GPU work.
# Usage and environment as in run.sh, with only the driver path as argument.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
lib=$(realpath "${1:?driver}")
export SYSROOT=${SYSROOT:-/root/mali-g2-project/driver/build-linux-sysroot}
export CLANG=${CLANG:-/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/clang}
export BUILD=${BUILD:-/tmp/fakekbase}
mkdir -p "$BUILD"
d=$(mktemp -d "$BUILD/images.XXXXXX")
"$CLANG" --target=aarch64-linux-gnu --sysroot="$SYSROOT" -fuse-ld=lld --rtlib=libgcc \
   --unwindlib=libgcc -std=c11 -O1 -Wall -Wextra -Werror -I"$here/../../driver/include" \
   -I"$here/../../driver/include/android_stub" "$here/../vulkan_csbench.c" -o "$d/bench" -ldl
cat > "$d/array.comp" <<'EOF'
#version 450
layout(local_size_x=1) in;
layout(binding=0, r32ui) uniform uimage2D imgs[COUNT];
void main() {
   uint i = gl_WorkGroupID.x % uint(COUNT);
   uvec4 v = imageLoad(imgs[i], ivec2(0));
   imageStore(imgs[0], ivec2(0), v + 1u);
}
EOF
export CSB_RECORD_ONLY=1 CSB_N=1 CSB_ROBUST=1 PANVK_G2_VT_TRACK=22754
export PANVK_G2_DIAGNOSTICS=1 PANVK_G2_TRACE=1 PANVK_G2_PASS_PROF=1 PANVK_G2_TRACE_AFTER_S=0
for n in 12 13 14 16 17; do
   glslangValidator -V -DCOUNT="$n" "$d/array.comp" -o "$d/$n.spv" >/dev/null
   export PANVK_G2_TRACE_FILE="$d/$n.trace"
   : > "$PANVK_G2_TRACE_FILE"
   sh "$here/run.sh" "$lib" "$d/bench" "$lib" "$d/$n.spv:1,1,1" > "$d/$n.log" 2>&1 ||
      { cat "$d/$n.log"; exit 1; }
   # A dynamic load covers the entire array. The constant write to element
   # zero must remain tracked even after all slots have been used for reads.
   awk -v n="$n" '
      / cdep / {
         seen++
         if ($8 !~ /^w=[0-9a-f]+\/[0-9a-f]+,$/) bad++
         if (n <= 16 && ($7 != "g=1000" || substr($8,3) != substr($9,3))) bad++
         if (n > 16 && ($7 != "g=1100" || $9 != "a=all")) bad++
      }
      END { exit (seen != 2 || bad) }
   ' "$PANVK_G2_TRACE_FILE" || { cat "$d/$n.log" "$PANVK_G2_TRACE_FILE"; exit 1; }
done
echo "Storage image tracking passed ($d)"
