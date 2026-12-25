#!/system/bin/sh
# The straight-line and branching shaders share one driver initialization per setting.
set -eu
[ "$(id -u)" != 0 ] || { echo "Run as an ordinary user" >&2; exit 2; }
lib=${1:?driver library path required}
export MESA_SHADER_CACHE_DISABLE=true CSRUN_ROBUST=1
unset CSRUN_LOAD CSRUN_GRID_CHECK
work=$(mktemp -d ./compact.XXXXXX)
export TMPDIR="$PWD/$work"
trap 'rm -f "$work"/62.spv.* "$work"/75.spv.* "$work"/84.spv.*; rmdir "$work"' EXIT
expected='62.spv: 0=1e2dfd0d 1=c2571f50 differ=0
75.spv: 0=1e2dfd0d 1=ad589e61 differ=0'
for cfg in 17 49; do
   echo "PAN_G2_SPILL=$cfg"
   result=$(PAN_G2_SPILL=$cfg CSRUN_DUMP="$work" \
      ./vulkan_csrun "$lib" 8 65536 3 62.spv 75.spv)
   echo "$result"
   [ "$result" = "$expected" ] || { echo "Unexpected output or repeat mismatch" >&2; exit 1; }
   (cd "$work" && sha256sum -c - <<'EOF'
d2998cfe77e59187b90af0e34618dd1f6b9ab6cfba1fb83c6f61e3472cdd777d  62.spv.out
91ebe456809b1c5a0280f4149f156b01d484d2b343976b22f333d115c460b7d3  75.spv.out
EOF
   )
   rm "$work/62.spv.out" "$work/75.spv.out"
done
echo "PAN_G2_SPILL=65"
result=$(PAN_G2_SPILL=65 CSRUN_DUMP="$work" ./vulkan_csrun "$lib" 8 65536 3 84.spv)
echo "$result"
[ "$result" = '84.spv: 0=1e2dfd0d 1=1df68851 differ=0' ] || exit 1
(cd "$work" && sha256sum -c - <<'EOF'
740016e5bc75a567eb7d7808fdaef9476b2181281294c1f6ad05e01824b8c0a1  84.spv.out
EOF
)
