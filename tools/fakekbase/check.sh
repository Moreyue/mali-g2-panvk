#!/bin/sh
# The glibc driver's way to the screen, checked without a tablet: tools/fakekbase/check.sh <glibc libvulkan_panfrost.so>
# (Linux or WSL). See run.sh for ROOT, QEMU, SYSROOT, CLANG and BUILD; ROOT also needs libvulkan and libwayland-server.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
export ROOT=${ROOT:-/root/ddeck/q/root} SYSROOT=${SYSROOT:-/root/mali-g2-project/driver/build-linux-sysroot}
export CLANG=${CLANG:-/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/clang} BUILD=${BUILD:-/tmp/fakekbase}
scanner=$(command -v wayland-scanner || echo "$SYSROOT/host/usr/bin/wayland-scanner")
mkdir -p "$BUILD"
xml=$(find "$SYSROOT/usr/share/wayland-protocols" -name 'linux-dmabuf-v1.xml' -o -name 'linux-dmabuf-unstable-v1.xml' | head -1)
"$scanner" server-header "$xml" "$BUILD/linux-dmabuf-server.h"
"$scanner" private-code "$xml" "$BUILD/linux-dmabuf.c"
"$CLANG" --target=aarch64-linux-gnu --sysroot="$SYSROOT" -fuse-ld=lld --rtlib=libgcc -O1 -g -Wall -I"$BUILD" \
   -I"$here/../../driver/include" -o "$BUILD/present" "$here/present.c" "$BUILD/linux-dmabuf.c" -lwayland-client \
   -lwayland-server -lpthread "$ROOT/usr/lib/aarch64-linux-gnu/libvulkan.so.1"
for d in VS FS GS_STRIP GS_DYNAMIC GS_STORE GS_ADJ TCS_TRI TCS_QUAD TCS_ONE TES_TRI TES_QUAD TES_LINE TES_POINT; do
   case $d in VS) s=vert ;; FS) s=frag ;; TCS*) s=tesc ;; TES*) s=tese ;; *) s=geom ;; esac
   n=$(echo $d | tr A-Z a-z)
   glslangValidator -V --target-env vulkan1.3 -S $s -D$d --vn ${n}_code -o "$BUILD/$n.h" "$here/geometry.glsl" > "$BUILD/$n.log" ||
      { cat "$BUILD/$n.log"; exit 1; }
done
"$CLANG" --target=aarch64-linux-gnu --sysroot="$SYSROOT" -fuse-ld=lld --rtlib=libgcc -O1 -g -Wall -I"$BUILD" \
   -I"$here/../../driver/include" -o "$BUILD/geometry" "$here/geometry.c" "$ROOT/usr/lib/aarch64-linux-gnu/libvulkan.so.1"
# All at once: each is one process of its own.
n=0
start() { # <program> <environment>
   n=$((n + 1))
   (export $2; timeout 300 sh "$here/run.sh" "$lib" "$BUILD/$1" > "$BUILD/out.$n" 2>&1; echo $? > "$BUILD/rc.$n") &
   echo "== $1, $2" > "$BUILD/name.$n"
}
lib=$1
start present X=0
start present FAKEKBASE_NO_SYNC_FILE=1
start present "PANVK_G2_WSI_AFBC=1 EXPECT_AFBC=1"
start geometry X=0
start geometry "PANVK_G2_GS=0 PANVK_G2_TESS=0 EXPECT_NO_GS=1 EXPECT_NO_TESS=1"
start geometry "PANVK_G2_TESS=0 EXPECT_NO_TESS=1"
start geometry "PANVK_G2_GS=0 EXPECT_NO_GS=1"
rm -rf "$BUILD/dump"; mkdir "$BUILD/dump"
start geometry "PANVK_G2_DIAGNOSTICS=1 PANVK_DEBUG=trace PANDECODE_DUMP_KEEP=64 PANDECODE_DUMP_FILE=$BUILD/dump/cs"
wait
fail=0
for i in $(seq $n); do
   cat "$BUILD/name.$i" "$BUILD/out.$i"
   [ "$(cat "$BUILD/rc.$i")" = 0 ] || fail=1
done
echo "== waits between the queues of the last one"
python3 -I "$here/tokens.py" "$BUILD"/dump/cs* || fail=1
exit $fail
