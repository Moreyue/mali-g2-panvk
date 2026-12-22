#!/system/bin/sh
# Occlusion queries (bin/vulkan_oq): the build with PANVK_G2_OQ_LAZY 1 and 0, PANVK_G2_PASS_MERGE 0 and 1, then
# PANVK_G2_OQ_LAZY=2, a negative control that has to fail. A second tag, if given, is run as it is, for comparison.
# usage: sh oqtest.sh <tag> [frames] [other tag] ; prints wrong=, dmesg, OQTEST_DONE. About 2 min.
R=/data/local/tmp/mali-g2; cd $R; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64; new=$1; fr=${2:-20}; old=$3; wrong=0
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then
  echo busy; echo OQTEST_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
oq() { t=$1; shift; env "$@" LD_LIBRARY_PATH=$LV timeout 300 $R/bin/vulkan_oq $R/drv/$t/libvulkan_panfrost.so $fr 2>&1; }
for l in 1 0; do for m in 0 1; do
  o=$(oq $new PANVK_G2_OQ_LAZY=$l PANVK_G2_PASS_MERGE=$m); echo "lazy=$l merge=$m: $(echo "$o" | grep RESULT)"
  echo "$o" | grep -v -E 'bad=0/[0-9]+ early=0/' | grep -v RESULT; echo "$o" | grep -q 'RESULT bad=0$' || wrong=1
done; done
[ -n "$old" ] && { echo "$old:"; oq $old X=1; }
echo "control, lazy=2:"; o=$(oq $new PANVK_G2_OQ_LAZY=2); echo "$o"; echo "$o" | grep -q 'RESULT bad=0$' && { wrong=1; echo "the control found nothing"; }
echo "wrong=$wrong"; echo "dmesg $(faults)"; echo OQTEST_DONE
