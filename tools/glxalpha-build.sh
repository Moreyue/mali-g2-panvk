# WSL: glxalpha for the session's own glibc and Mesa (tools/docs/BUILD_AND_TEST.md says how to run it).
set -e
cd "$(dirname "$0")"; mkdir -p build/bin
S=${SYSROOT:-/root/mali-g2-project/driver/build-linux-sysroot}
/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/clang --target=aarch64-linux-gnu --sysroot="$S" -fuse-ld=lld \
  --rtlib=libgcc -O1 -Wall -Wno-unused-parameter -o build/bin/glxalpha glxalpha.c -ldl
