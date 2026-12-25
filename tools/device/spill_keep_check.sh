#!/system/bin/sh
# Build spill_pressure.comp with SPILL_BRANCH=1 and WORDS=64, 80, 96.
set -eu
[ "$(id -u)" != 0 ] || { echo "Run as an ordinary user" >&2; exit 2; }
lib=${1:?Android driver library path required}
export MESA_SHADER_CACHE_DISABLE=true CSRUN_ROBUST=1
unset CSRUN_LOAD CSRUN_DUMP
expected='64.spv: 0=1e2dfd0d 1=14c617f0 differ=0
80.spv: 0=1e2dfd0d 1=66dd6323 differ=0
96.spv: 0=1e2dfd0d 1=0e18c68d differ=0'
for cfg in 1 5; do
   echo "PAN_G2_SPILL=$cfg"
   result=$(PAN_G2_SPILL=$cfg ./vulkan_csrun "$lib" 8 65536 3 64.spv 80.spv 96.spv)
   echo "$result"
   [ "$result" = "$expected" ] || { echo "Output or repeat mismatch" >&2; exit 1; }
done
echo "Both configurations match the reference"
