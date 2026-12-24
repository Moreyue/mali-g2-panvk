#!/bin/sh
# Build the driver in WSL from the Windows working tree, without committing first.
#
# usage (Git Bash on Windows): tools/wsl-build.sh <label> [--pkg|--droiddeck]
#   Brings the WSL clone (/root/mali-g2-project in Ubuntu-26.04) to the same commit as this tree,
#   applies `git diff HEAD -- driver` on top, runs driver/build.sh, and copies the stripped
#   libvulkan_panfrost.so to tools/work/builds/<label>/. With --pkg it also packages a ZIP
#   (the label must be new, or the app keeps the old driver) into the same folder.
#   --droiddeck also builds the glibc driver (driver/build-linux.sh, JOBS=8) and packages both for DroidDeck.
#   REV=<commit> builds that commit as is, without the working-tree diff.
#   BUILD_ENV="OPT=0 BUILD_DIR=build-o2" passes settings on to driver/build.sh.
#   CPUS=8 builds on that many processors only (a full build on all of them may have crashed the PC once).
set -eu
label=${1:?label}
pkg=${2:-}
root=$(cd "$(dirname "$0")/.." && pwd)
out="$root/tools/work/builds/$label"
mkdir -p "$out"
if [ -n "${REV:-}" ]; then
   head=$(git -C "$root" rev-parse "$REV")
   : > "$out/driver.patch"
else
   head=$(git -C "$root" rev-parse HEAD)
   git -C "$root" diff HEAD --binary -- driver > "$out/driver.patch"
fi
wout=$(wsl -d Ubuntu-26.04 -u root -- wslpath -a "$(cygpath -m "$out")" | tr -d '\r')
cat > "$out/inner.sh" <<EOF
set -e
export PATH=/usr/lib/llvm-17/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
cd /root/mali-g2-project
git cat-file -e $head 2>/dev/null || git fetch -q origin
git checkout -q -- driver tools
git clean -fdq driver/src driver/android driver/include driver/linux
rm -f driver/build-linux.sh; git checkout -q -- driver
git checkout -q --detach $head
if [ -s '$wout/driver.patch' ]; then git apply '$wout/driver.patch'; fi
cd driver
# panfrost_compile for v7 libpan shaders now and then aborts in list_validate; a rerun passes. Keep the core.
mkdir -p /root/cores; sysctl -qw kernel.core_pattern=/root/cores/%e.%p.%t || true; ulimit -c unlimited
export ${BUILD_ENV:-X=0}; B=\${BUILD_DIR:-build-android}
./build.sh /opt/android-ndk-r29 > '$wout/build.log' 2>&1 || { tail -40 '$wout/build.log'; exit 1; }
cp \$B/libvulkan_panfrost.so '$wout/libvulkan_panfrost.so'
# with symbols, for tools/cpuprof_syms.py --so; the last 8 builds
mkdir -p /root/syms; cp \$B/src/panfrost/vulkan/libvulkan_panfrost.so /root/syms/$label.so; ls -t /root/syms/*.so | tail -n +9 | xargs -r rm -f
if [ '$pkg' = --pkg ]; then
   python3 android/package.py \$B/libvulkan_panfrost.so '$wout' '$label'
fi
if [ '$pkg' = --droiddeck ]; then
   JOBS=${JOBS:-8} ANDROID_LIB=\$B/libvulkan_panfrost.so BUILD_DIR=build-linux OUT='$wout' TAG='$label' \
      sh build-linux.sh /opt/android-ndk-r29 > '$wout/build-linux.log' 2>&1 || { tail -40 '$wout/build-linux.log'; exit 1; }
   cp build-linux/src/panfrost/vulkan/libvulkan_panfrost.so /root/syms/$label-linux.so
   tail -3 '$wout/build-linux.log'
fi
EOF
MSYS_NO_PATHCONV=1 wsl -d Ubuntu-26.04 -u root -- ${CPUS:+taskset -c 0-$((CPUS - 1))} bash "$wout/inner.sh"
ls -la "$out"
