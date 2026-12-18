#!/bin/sh
# Build tools/build/bin/vulkan_robust and vulkan_bufbench with their SPIR-V headers (WSL, NDK r29).
set -e
cd "$(dirname "$0")"
N=/opt/android-ndk-r29
mkdir -p build/bin
for t in robust bufbench; do
  $N/shader-tools/linux-x86_64/glslc -fshader-stage=comp -mfmt=num fixtures/$t.comp -o /tmp/$t.inc
  { echo "/* Generated from fixtures/$t.comp by robust-build.sh */"; echo "static const uint32_t ${t}_spv[] = {"; cat /tmp/$t.inc; echo "};"; } > ${t}_spv.h
  $N/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android33-clang -std=c11 -Wall -Wextra -O2 \
    -I../driver/include -I../driver/include/android_stub vulkan_$t.c -o build/bin/vulkan_$t -ldl
done
ls -la build/bin/vulkan_robust build/bin/vulkan_bufbench
