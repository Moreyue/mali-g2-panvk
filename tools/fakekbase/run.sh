#!/bin/sh
# Run an arm64 Linux program with the glibc driver on the stand-in for /dev/mali0 (fakekbase.c), under qemu-user.
#
# usage (Linux or WSL): tools/fakekbase/run.sh <glibc libvulkan_panfrost.so> <program> [args]
#   ROOT is a directory with the program's arm64 libraries (default /root/ddeck/q/root), QEMU the emulator,
#   SYSROOT and CLANG what fakekbase.so is compiled with. BUILD is where it goes.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
lib=$(realpath "${1:?driver}"); shift
ROOT=${ROOT:-/root/ddeck/q/root}
QEMU=${QEMU:-/root/ddeck/q/usr/bin/qemu-aarch64}
SYSROOT=${SYSROOT:-/root/mali-g2-project/driver/build-linux-sysroot}
CLANG=${CLANG:-/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/clang}
BUILD=${BUILD:-/tmp/fakekbase}
mkdir -p "$BUILD"
if [ ! "$BUILD/fakekbase.so" -nt "$here/fakekbase.c" ]; then
   "$CLANG" --target=aarch64-linux-gnu --sysroot="$SYSROOT" -fuse-ld=lld --rtlib=libgcc -O1 -g -Wall -shared -fPIC \
      -o "$BUILD/fakekbase.$$" "$here/fakekbase.c"
   mv "$BUILD/fakekbase.$$" "$BUILD/fakekbase.so"
fi
printf '{"file_format_version":"1.0.0","ICD":{"library_path":"%s","api_version":"1.4.0"}}\n' "$lib" > "$BUILD/icd.$$"
mv "$BUILD/icd.$$" "$BUILD/icd.json" # whole at once: check.sh runs several of these
[ -n "${NOFAKE:-}" ] || set -- -E LD_PRELOAD="$BUILD/fakekbase.so" "$@"
exec "$QEMU" -L "$ROOT" -E VK_DRIVER_FILES="$BUILD/icd.json" -E VK_LOADER_LAYERS_DISABLE='~all~' \
   -E MESA_SHADER_CACHE_DISABLE=true "$@"
