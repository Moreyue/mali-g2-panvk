# One batch of random programs on one build, with the switches under test pinned to the driver's defaults: whatever props a chain sets
# does not matter. Change them here when a default changes.
# [B=<binary>] sh fz.sh <drv tag> <first seed> <programs> <items> [ENV=value...]
R=/data/local/tmp/mali-g2; t=$1; a=$2; n=$3; i=$4; shift 4
export PANVK_G2_VT_ASYNC=13 PANVK_G2_INV_LAZY=3 PANVK_G2_PASS_MERGE=1 PANVK_G2_IDVS_EARLY=2 PANVK_G2_BARRIER_SKIP=0 PANVK_G2_BARRIER_SKIP_PAIRS=0
for e in "$@"; do export "$e"; done
echo "== $t seeds $a+$n items $i $*"
LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64 $R/bin/${B:-vulkan_syncfuzz} $R/drv/$t/libvulkan_panfrost.so $a $n $i 2>&1 | grep -v WARNING
