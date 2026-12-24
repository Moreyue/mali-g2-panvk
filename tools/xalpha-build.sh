# WSL: xalpha for the glibc runtime on the tablet (tools/device/lx.sh explains lrt/).
set -e
cd "$(dirname "$0")"; mkdir -p build/bin
S=${SYSROOT:-/root/mali-g2-project/driver/build-linux-sysroot}
/opt/android-ndk-r29/toolchains/llvm/prebuilt/linux-x86_64/bin/clang --target=aarch64-linux-gnu --sysroot="$S" -fuse-ld=lld \
  --rtlib=libgcc -O1 -Wall -o build/bin/xalpha xalpha.c -lxcb
