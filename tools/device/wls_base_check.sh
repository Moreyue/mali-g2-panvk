#!/system/bin/sh
# Run beside vulkan_csrun and the Vulkan 1.1 build of wls_base.comp.
set -eu
[ "$(id -u)" != 0 ] || { echo "Run as an ordinary user" >&2; exit 2; }
lib=${1:?driver library path required}
export MESA_SHADER_CACHE_DISABLE=true CSRUN_ROBUST=1
unset CSRUN_LOAD
work=$(mktemp -d ./wls.XXXXXX)
trap 'rm -f "$work/wls_base.spv.out" "$work/wls_base.spv.differ"; rmdir "$work"' EXIT
# 1024 invocations x four 32-bit results, remainder of the 4 MiB buffer zero.
expected=2615583194ace8621e6c64657b11a76a80f07cae0dec6d4b72c5def7ca6bb1cf
for pair in 5/4 37/4 5/36; do
   echo "PAN_G2_BDA_PUSH=${pair%/*} PAN_G2_GCM_VN=${pair#*/}"
   result=$(PAN_G2_BDA_PUSH=${pair%/*} PAN_G2_GCM_VN=${pair#*/} CSRUN_DUMP="$work" \
      ./vulkan_csrun "$lib" 32 0 3 wls_base.spv)
   echo "$result"
   [ "$result" = "wls_base.spv: 0=191a6ecc differ=0" ]
   digest=$(sha256sum "$work/wls_base.spv.out")
   [ "${digest%% *}" = "$expected" ] || { echo "unexpected output: $digest" >&2; exit 1; }
   rm "$work/wls_base.spv.out"
done
echo "All three outputs match the reference"
