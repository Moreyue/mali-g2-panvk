#!/system/bin/sh
# Compare the compute ALU scheduler with and without early reads.
set -eu
[ "$(id -u)" != 0 ] || { echo "Run as an ordinary user" >&2; exit 2; }
lib=${1:?Android driver library required}
base=${2:-3899647}
[ "$((base & 536870912))" = 0 ] || exit 2
alu=$((base | 67108864))
tex=$((alu | 536870912))
work=$(mktemp -d ./wait_tex.XXXXXX)
trap 'rm -f "$work/ref" "$work/test"; rmdir "$work"' EXIT
export MESA_SHADER_CACHE_DISABLE=true FSRUN_TEX_FORMAT_b3=97
unset FSRUN_COMPILE_ONLY FSRUN_TEX_SIZE FSRUN_SET
for size in 128 512; do
   frames=3
   [ "$size" != 512 ] || frames=61
   for cfg in "$base" "$alu" "$tex" "$tex" "$alu" "$base"; do
      echo "size=$size PAN_G2_ISEL=$cfg"
      PAN_G2_ISEL=$cfg FSRUN_DUMP="$work/test" ./vulkan_fsrun "$lib" \
         wait_tex.spv "$size" "$size" "$frames"
      [ "$(wc -c < "$work/test")" -eq "$((size * size * 8))" ]
      if [ -f "$work/ref" ]; then
         cmp "$work/test" "$work/ref"
         rm "$work/test"
      else
         mv "$work/test" "$work/ref"
      fi
   done
   rm "$work/ref"
   echo "$size matched"
done
