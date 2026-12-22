#!/system/bin/sh
# vulkan_vtdep case 60 (warfs): a slow fragment shader reads X, a barrier, the next pass on the same target overwrites X
# from its fragment shader in another tile. IRD only orders the attachments. On each driver given and the vendor's, with
# PANVK_G2_PASS_MERGE 0 and 1 (nothing for the vendor), cut 0 and 1. usage: sh seq450.sh <tag>... (waits for seq449)
R=/data/local/tmp/mali-g2; cd $R; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64; B=$R/bin/vulkan_vtdep_war
M=debug.mesa.panvk.g2.pass.merge
while ! grep -q SEQ449_DONE sgtotk/seq449.txt; do sleep 5; done
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then
  echo busy; echo SEQ450_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
trap 'setprop $M ""; echo "dmesg $(faults)"; echo SEQ450_DONE' EXIT; trap 'exit 4' INT TERM HUP
for tag in "$@" vendor; do
  d=$R/drv/$tag/libvulkan_panfrost.so; [ $tag = vendor ] && d=/vendor/lib64/hw/vulkan.mali.so
  for v in 0 1; do setprop $M $v; for cut in 0 1; do
    echo "$tag merge=$v cut=$cut: $(LD_LIBRARY_PATH=$LV VTDEP_ONLY=60 timeout 200 $B $d 6 20000 $cut 2> /dev/null | grep -E '^mrg.*bad=')"
    [ "$(faults)" = 0 ] || { echo "fault, stop"; exit 5; }
  done; done
done
