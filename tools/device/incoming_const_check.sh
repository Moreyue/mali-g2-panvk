#!/system/bin/sh
# Run beside vulkan_csrun and the Vulkan 1.1 build of incoming_const.comp.
set -eu
[ "$(id -u)" != 0 ] || { echo "Run as an ordinary user" >&2; exit 2; }
lib=${1:?driver library path required}
export MESA_SHADER_CACHE_DISABLE=true
unset CSRUN_LOAD CSRUN_ROBUST
work=$(mktemp -d ./const.XXXXXX)
trap 'rm -f "$work/incoming_const.spv.out" "$work/incoming_const.spv.differ"; rmdir "$work"' EXIT
# tools/analysis/incoming_const.py covers all 4 MiB, including unwritten slots.
expected=9ab16dffc1692d58454f8274b37e05573036de77ef0c5fc350376a3c1656b53b
for cfg in 4 12; do
   echo "PAN_G2_GCM_VN=$cfg"
   result=$(PAN_G2_GCM_VN=$cfg CSRUN_DUMP="$work" ./vulkan_csrun "$lib" 32 0 3 incoming_const.spv)
   echo "$result"
   [ "$result" = "incoming_const.spv: 0=51411641 differ=0" ]
   digest=$(sha256sum "$work/incoming_const.spv.out")
   [ "${digest%% *}" = "$expected" ] || { echo "unexpected output: $digest" >&2; exit 1; }
   rm "$work/incoming_const.spv.out"
done
echo "Both outputs match the reference"
