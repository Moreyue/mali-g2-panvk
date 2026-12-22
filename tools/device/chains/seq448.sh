#!/system/bin/sh
# Narrow barriers: vulkan_vtdep cases 57 imgcs (colour output -> compute shaders only), 58 imgcs2 (in two barriers) and 59 imgtwo
# (colour output -> vertex shaders without visibility, then the usual barrier), next to 55 (img), alone and with 8 other
# processes, cut 0 and 1, on each driver given and the vendor's. Then the first wrong steps on the first driver.
# usage: sh seq448.sh <tag>... (waits for seq447)
R=/data/local/tmp/mali-g2; cd $R; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64; B=$R/bin/vulkan_vtdep_img
while ! grep -q SEQ447_DONE sgtotk/seq447.txt; do sleep 5; done
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then
  echo busy; echo SEQ448_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
trap 'for p in $(pidof vulkan_vtdep_img); do kill -9 $p; done; echo "dmesg $(faults)"; echo SEQ448_DONE' EXIT; trap 'exit 4' INT TERM HUP
lib() { [ $1 = vendor ] && echo /vendor/lib64/hw/vulkan.mali.so || echo $R/drv/$1/libvulkan_panfrost.so; }
vt() { LD_LIBRARY_PATH=$LV VTDEP_ONLY=$1 timeout 200 $B $(lib $2) $3 20000 $4 2> /dev/null; }
for tag in "$@"; do for load in 0 8; do for cut in 0 1; do
  i=0; while [ $i -lt $load ]; do (while :; do vt 54 $tag 20 0 > /dev/null; done) & i=$((i+1)); done
  o=; for c in 55 57 58 59; do o="$o $(vt $c $tag 8 $cut | grep '^mrg.*bad=' | cut -d' ' -f1,2)"; done
  echo "$tag load=$load cut=$cut:$o"
  for j in $(jobs -p); do kill -9 $j 2> /dev/null; done; for p in $(pidof vulkan_vtdep_img); do kill -9 $p; done; wait 2> /dev/null
done; done; done
for c in 57 58 59; do echo "== $1 case $c"; vt $c $1 3 0 | head -8; done
