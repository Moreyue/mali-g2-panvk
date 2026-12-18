#!/bin/sh
# Build tools/build/bin/vulkan_robust and tools/robust_spv.h (WSL, NDK r29).
set -e
cd "$(dirname "$0")"
N=/opt/android-ndk-r29
$N/shader-tools/linux-x86_64/glslc -fshader-stage=comp -mfmt=num fixtures/robust.comp -o /tmp/robust.inc
{ echo "/* Generated from fixtures/robust.comp by robust-build.sh */"; echo "static const uint32_t robust_spv[] = {"; cat /tmp/robust.inc; echo "};"; } > robust_spv.h
mkdir -p build/bin
$N/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android33-clang -std=c11 -Wall -Wextra -O2 \
  -I../driver/include -I../driver/include/android_stub vulkan_robust.c -o build/bin/vulkan_robust -ldl
ls -la build/bin/vulkan_robust
