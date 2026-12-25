#!/system/bin/sh
set -eu
[ "$(id -u)" != 0 ] || { echo "Run as an ordinary user" >&2; exit 2; }
lib=${1:?driver library path required}
export MESA_SHADER_CACHE_DISABLE=true CSRUN_ROBUST=1
unset CSRUN_LOAD
work=$(mktemp -d ./branch.XXXXXX)
trap 'rm -f "$work/branch_load.spv.out" "$work/branch_load.spv.differ"; rmdir "$work"' EXIT
# tools/analysis/branch_load.py covers both 4 MiB buffers.
expected=12f619e04678e3c50082e948d9a42cdfe18792462f6674f5b2c89e0600f2485e
for cfg in 4 20; do
   echo "PAN_G2_GCM_VN=$cfg"
   result=$(PAN_G2_GCM_VN=$cfg CSRUN_DUMP="$work" ./vulkan_csrun "$lib" 32 65536 3 branch_load.spv)
   echo "$result"
   [ "$result" = "branch_load.spv: 1=9ff44167 0=68134906 differ=0" ]
   digest=$(sha256sum "$work/branch_load.spv.out")
   [ "${digest%% *}" = "$expected" ] || { echo "unexpected output: $digest" >&2; exit 1; }
   rm "$work/branch_load.spv.out"
done
