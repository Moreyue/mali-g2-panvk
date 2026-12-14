#!/bin/sh
# Build csdecode for Android (aarch64 bionic, NDK r29) against driver/build-android static libs, so
# snapshots too large to copy off the tablet can be decoded there.
set -e
H=$(cd "$(dirname "$0")" && pwd)
D=/root/mali-g2-project/driver
B=$D/build-android
G=$B/src/panfrost/genxml
CC=/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android31-clang
cd "$B"
FLAGS=$(python3 -c "
import json,shlex
for e in json.load(open('compile_commands.json')):
    if e['file'].endswith('decode_csf.c') and 'v15' in e['output']:
        print(' '.join(a for a in shlex.split(e['command']) if a[:2] in ('-I','-D') or a.startswith('-std')))
        break
")
$CC -O1 $FLAGS -DPAN_ARCH=15 \
  -I$D/src/panfrost/genxml -I$B/src/panfrost/genxml \
  "$H/csdecode.c" -x c "$H/src/decode_csf_v15.c" -x none -s -o "$H/csdecode-android" \
  -Wl,--start-group \
  $(ls $G/libpanfrost_decode.a $G/libpandecode-arch-v*.a 2>/dev/null) \
  $(find $B/src/panfrost $B/src/compiler $B/src/util $B/src/c11 -name '*.a' | grep -v -E 'vulkan|libvulkan' | tr '\n' ' ') \
  $(find $B/subprojects -name '*.a' 2>/dev/null | tr '\n' ' ') \
  -Wl,--end-group -lm -ldl -lz -llog -static-libstdc++ -lc++_static 2>&1 | grep -v warning | head -30
ls -la "$H/csdecode-android"
