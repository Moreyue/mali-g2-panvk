#!/system/bin/sh
# Cases 57-59 again (compute shaders sampling what a pass has just drawn, narrow barriers), the target now as small as the
# one of img (bin/vulkan_vtdep_strip), on each driver given: PANVK_G2_PASS_MERGE 0 and 1, alone and with 8 other processes,
# cut 0 and 1; g2.inv.by.stage=0 on the first driver; then recstat passmerge of the mrg cases, long enough for a line.
# usage: sh seq452.sh <tag>... (waits for seq450)
R=/data/local/tmp/mali-g2; cd $R; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64; B=$R/bin/vulkan_vtdep_strip
M=debug.mesa.panvk.g2.pass.merge; I=debug.mesa.panvk.g2.inv.by.stage; L=$R/sgtotk/seq452-ev.log
while ! grep -q SEQ450_DONE sgtotk/seq450.txt; do sleep 5; done
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then
  echo busy; echo SEQ452_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() { for p in $(pidof vulkan_vtdep_strip); do kill -9 $p; done
  for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done; rm -f $L
  echo "dmesg $(faults)"; echo SEQ452_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
vt() { LD_LIBRARY_PATH=$LV VTDEP_ONLY=$1 timeout 200 $B $R/drv/$2/libvulkan_panfrost.so $3 20000 $4 2> /dev/null; }
row() { # label tag
  for load in 0 8; do for cut in 0 1; do
    i=0; while [ $i -lt $load ]; do (while :; do vt 54 $2 20 0 > /dev/null; done) & i=$((i+1)); done
    o=; for c in 55 57 58 59; do o="$o $(vt $c $2 8 $cut | grep '^mrg.*bad=' | cut -d' ' -f1,2)"; done
    echo "$2 $1 load=$load cut=$cut:$o"
    for j in $(jobs -p); do kill -9 $j 2> /dev/null; done; for p in $(pidof vulkan_vtdep_strip); do kill -9 $p; done; wait 2> /dev/null
  done; done
  [ "$(faults)" = 0 ] || { echo "fault after $2 $1, stop"; exit 5; }; }
for tag in "$@"; do for v in 0 1; do setprop $M $v; row merge=$v $tag; done; done
setprop $M 0; setprop $I 0; row "merge=0 inv.by.stage=0" $1; setprop $I ""
setprop $M 1; setprop debug.mesa.panvk.g2.diagnostics 1; setprop debug.mesa.panvk.g2.trace.file $L; setprop debug.mesa.panvk.g2.trace.after.s 100000
for c in 50 51 52 53 54 55 57 60; do rm -f $L; touch $L; vt $c $1 1500 0 | grep '^mrg' | tail -1 | cut -c1-60
  echo "  case $c $(grep -h passmerge $L | tail -1 | grep -o 'hold=.*' | cut -c1-200)"; done
