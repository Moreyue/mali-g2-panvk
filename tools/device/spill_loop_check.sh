#!/system/bin/sh
set -eu
[ "$(id -u)" != 0 ] || { echo "Run as an ordinary user" >&2; exit 2; }
lib=${1:?driver library path required}
export MESA_SHADER_CACHE_DISABLE=true CSRUN_ROBUST=1
unset CSRUN_LOAD
work=$(mktemp -d ./loop.XXXXXX)
trap 'rm -f "$work/spill_loop.spv.out" "$work/spill_loop.spv.differ"; rmdir "$work"' EXIT
expected=c0e7105b77e772437a7724fc186491d4177c6e9697ed136c770228f7d1173fbd
for cfg in 1 5 17; do
   echo "PAN_G2_SPILL=$cfg"
   result=$(PAN_G2_SPILL=$cfg CSRUN_DUMP="$work" ./vulkan_csrun "$lib" 8 65536 3 spill_loop.spv)
   echo "$result"
   [ "$result" = "spill_loop.spv: 0=1e2dfd0d 1=23ff5079 differ=0" ]
   digest=$(sha256sum "$work/spill_loop.spv.out")
   [ "${digest%% *}" = "$expected" ] || { echo "unexpected output: $digest" >&2; exit 1; }
   rm "$work/spill_loop.spv.out"
done
