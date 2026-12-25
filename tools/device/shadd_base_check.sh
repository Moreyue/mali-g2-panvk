#!/system/bin/sh
# Run beside vulkan_csrun and the Vulkan 1.1 build of shadd_base.comp.
set -eu
[ "$(id -u)" != 0 ] || { echo "Run as an ordinary user" >&2; exit 2; }
lib=${1:?driver library path required}
export MESA_SHADER_CACHE_DISABLE=true CSRUN_ROBUST=1
unset CSRUN_LOAD
work=$(mktemp -d ./shadd.XXXXXX)
trap 'rm -f "$work/shadd_base.spv.out" "$work/shadd_base.spv.differ"; rmdir "$work"' EXIT
# 1024 invocations x four 64-bit sums, remainder of the 4 MiB buffer zero.
expected=abd2274b23e651a5a600ce649c437b0ca87f7b60aefed74a288f1a2d6505c765
for cfg in 5 21; do
   echo "PAN_G2_BDA_PUSH=$cfg"
   result=$(PAN_G2_BDA_PUSH=$cfg CSRUN_DUMP="$work" ./vulkan_csrun "$lib" 16 0 3 shadd_base.spv)
   echo "$result"
   [ "$result" = "shadd_base.spv: 0=260357e4 differ=0" ]
   digest=$(sha256sum "$work/shadd_base.spv.out")
   [ "${digest%% *}" = "$expected" ] || { echo "unexpected output: $digest" >&2; exit 1; }
   rm "$work/shadd_base.spv.out"
done
echo "Both outputs match the reference"
