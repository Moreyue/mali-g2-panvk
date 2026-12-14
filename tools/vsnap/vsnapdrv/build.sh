#!/bin/sh
set -e
H=$(cd "$(dirname "$0")" && pwd)
D=/root/mali-g2-project/driver
CC=/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang
INC=$(find $D/include -name hwvulkan.h | head -1 | xargs dirname | xargs dirname)
$CC -O2 -shared -fPIC -fvisibility=hidden -I$INC -I$D/include -o "$H/libvulkan_panfrost.so" "$H/vsnapdrv.c" -ldl -llog
ls -la "$H/libvulkan_panfrost.so"
