#!/system/bin/sh
set -eu
[ "$(id -u)" != 0 ] || { echo "Run as an ordinary user" >&2; exit 2; }
lib=${1:?driver library path required}
export MESA_SHADER_CACHE_DISABLE=true CSRUN_ROBUST=1 CSRUN_GRID_CHECK=1
unset CSRUN_LOAD
work=$(mktemp -d ./grid.XXXXXX)
trap 'rm -f "$work/grid_reuse.spv.out" "$work/grid_reuse.spv.differ"; rmdir "$work"' EXIT
expected=570319c82c407f48736aaf79e523b4c0e2ff9d3b8241202c527c2b48edeedc31
for mode in 0 4 3 7; do
   echo "PANVK_G2_DISPATCH_PACK=$mode"
   result=$(PANVK_G2_DISPATCH_PACK=$mode CSRUN_DUMP="$work" \
      ./vulkan_csrun "$lib" 1 0 3 grid_reuse.spv)
   echo "$result"
   [ "$result" = "grid_reuse.spv: 0=26000897 differ=0" ]
   digest=$(sha256sum "$work/grid_reuse.spv.out")
   [ "${digest%% *}" = "$expected" ] || { echo "unexpected grid output: $digest" >&2; exit 1; }
   rm "$work/grid_reuse.spv.out"
done
