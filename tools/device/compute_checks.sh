#!/system/bin/sh
# Run in the extracted bundle. Keep the verbose log here and return one line per test.
set -eu
[ "$(id -u)" != 0 ] || { echo "Run as an ordinary user" >&2; exit 2; }
lib=${1:?Android driver library path required}
[ -r "$lib" ] && [ -x ./vulkan_csrun ] || { echo "Check driver and vulkan_csrun permissions" >&2; exit 2; }
umask 077
log=$(mktemp ./compute.XXXXXX)
echo "log=$log"
if ! sha256sum -c SHA256SUMS > "$log" 2>&1; then
   cat "$log" >&2
   exit 1
fi
unset PAN_G2_SPILL PAN_G2_GCM_VN PAN_G2_BDA_PUSH CSRUN_GRID_CHECK
driver=$(sha256sum "$lib")
echo "$driver"
echo "$driver" >> "$log"
failed=0
run_check() {
   name=$1
   shift
   echo "=== $name ===" >> "$log"
   if sh "${name}_check.sh" "$lib" "$@" >> "$log" 2>&1; then
      echo "PASS $name"
   else
      echo "FAIL $name" >&2
      failed=1
   fi
}
run_check incoming_const
run_check branch_load
run_check wls_base
run_check spill_keep --half
run_check spill_loop
run_check shadd_base
run_check grid_reuse
run_check spill_compact
exit "$failed"
