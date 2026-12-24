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
fail=0
for env in "X=0" "FAKEKBASE_NO_SYNC_FILE=1" "PANVK_G2_WSI_AFBC=1 EXPECT_AFBC=1"; do
   echo "== $env"
   (export $env; timeout 60 sh "$here/run.sh" "$1" "$BUILD/present") || fail=1
done
exit $fail
