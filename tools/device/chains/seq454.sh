#!/system/bin/sh
# Cases 61-63 of vulkan_vtdep (a fragment shader samples what the pass before has drawn: on another target after a narrow
# or a wide barrier, on its own target), on each driver given, PANVK_G2_PASS_MERGE 0 and 1, alone and with 8 other
# processes, cut 0 and 1. usage: sh seq454.sh <binary> <tag>...
R=/data/local/tmp/mali-g2; cd $R; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64; B=$R/bin/${1:?binary}; shift
M=debug.mesa.panvk.g2.pass.merge
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then
  echo busy; echo SEQ454_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime); n=${B##*/}
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
old=$(getprop $M)
trap 'for p in $(pidof $n); do kill -9 $p; done; setprop $M "$old"; echo "dmesg $(faults)"; echo SEQ454_DONE' EXIT; trap 'exit 4' INT TERM HUP
vt() { LD_LIBRARY_PATH=$LV VTDEP_ONLY=$1 timeout 200 $B $R/drv/$2/libvulkan_panfrost.so $3 20000 $4 2> /dev/null; }
for tag in "$@"; do for v in 0 1; do setprop $M $v; for load in 0 8; do for cut in 0 1; do
  i=0; while [ $i -lt $load ]; do (while :; do vt 54 $tag 20 0 > /dev/null; done) & i=$((i+1)); done
  o=; for c in 61 62 63; do o="$o $(vt $c $tag 8 $cut | grep '^mrg.*bad=')"; done
  echo "$tag merge=$v load=$load cut=$cut:$o"
  for j in $(jobs -p); do kill -9 $j 2> /dev/null; done; for p in $(pidof $n); do kill -9 $p; done; wait 2> /dev/null
  [ "$(faults)" = 0 ] || { echo "fault, stop"; exit 5; }
done; done; done; done
