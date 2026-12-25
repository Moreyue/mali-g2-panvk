#!/system/bin/sh
# Run in a writable test directory as an ordinary user. Supply the library
# path and optionally the baseline PAN_G2_ISEL (12288255 for Linux).
# Place vulkan_vinput, vulkan_fsrun and glslangValidator -V outputs for
# tools/fixtures/fsrun_tx_{dual,shadow}.frag beside this script.
# Use VINPUT_REBIND_STRIDES=1 to isolate dynamic stride state reuse.
set -eu
lib=${1:?driver library path required}
base=${2:-3899647}
test=$((base | 268435456))
[ "$base" != "$test" ] || { echo "baseline already enables bit 28" >&2; exit 2; }
export MESA_SHADER_CACHE_DISABLE=true
unset FSRUN_COMPILE_ONLY VINPUT_COUNT
work=$(mktemp -d ./gfxwait.XXXXXX)
trap 'rm -f "$work/base" "$work/test"; rmdir "$work"' EXIT

for mode in base test; do
   if [ "$mode" = base ]; then cfg=$base; else cfg=$test; fi
   echo "PAN_G2_ISEL=$cfg VINPUT_REBIND_STRIDES=${VINPUT_REBIND_STRIDES-unset}"
   PAN_G2_ISEL=$cfg ./vulkan_vinput "$lib" 4 446 128
done

for name in dual shadow; do
   for mode in base test; do
      if [ "$mode" = base ]; then cfg=$base; else cfg=$test; fi
      PAN_G2_ISEL=$cfg FSRUN_DUMP="$work/$mode" ./vulkan_fsrun "$lib" \
         "fsrun_tx_$name.frag.spv" 64 32 2 109
      # 64 x 32 RGBA32F. Reject a missing, short or stale dump.
      [ "$(wc -c < "$work/$mode")" -eq 32768 ]
   done
   cmp "$work/base" "$work/test"
   echo "$name matched"
   rm "$work/base" "$work/test"
done
