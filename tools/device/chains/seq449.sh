#!/system/bin/sh
# The cases of seq448 (55 img, 57 imgcs, 58 imgcs2, 59 imgtwo) with PANVK_G2_PASS_MERGE=1, on each driver given, cut 0, 1
# and 2, alone and with 8 other processes; the negative control g2.ird=27 (no invalidate behind fragment work: at least one
# case has to fail) with the knob at 0 and 1; and recstat passmerge of each case (the job has to be held and closed by cs).
# usage: sh seq449.sh <tag>... (waits for seq448)
R=/data/local/tmp/mali-g2; cd $R; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64; B=$R/bin/vulkan_vtdep_img
M=debug.mesa.panvk.g2.pass.merge; I=debug.mesa.panvk.g2.ird; L=$R/sgtotk/seq449-ev.log
while ! grep -q SEQ448_DONE sgtotk/seq448.txt; do sleep 5; done
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then
  echo busy; echo SEQ449_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() { for p in $(pidof vulkan_vtdep_img); do kill -9 $p; done
  for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done; rm -f $L
  echo "dmesg $(faults)"; echo SEQ449_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
vt() { LD_LIBRARY_PATH=$LV VTDEP_ONLY=$1 timeout 200 $B $R/drv/$2/libvulkan_panfrost.so $3 20000 $4 2> /dev/null; }
row() { # label tag load cuts
  for cut in $4; do
    i=0; while [ $i -lt $3 ]; do (while :; do vt 54 $2 20 0 > /dev/null; done) & i=$((i+1)); done
    o=; for c in 55 57 58 59; do o="$o $(vt $c $2 8 $cut | grep '^mrg.*bad=' | cut -d' ' -f1,2)"; done
    echo "$2 $1 load=$3 cut=$cut:$o"
    for j in $(jobs -p); do kill -9 $j 2> /dev/null; done; for p in $(pidof vulkan_vtdep_img); do kill -9 $p; done; wait 2> /dev/null
  done
  [ "$(faults)" = 0 ] || { echo "fault after $2 $1, stop"; dmesg | tail -40 > sgtotk/seq449-dmesg.txt; exit 5; }; }
for tag in "$@"; do
  setprop $M 1; row merge=1 $tag 0 "0 1 2"; row merge=1 $tag 8 "0 1 2"
  setprop $I 27; row "merge=1 ird=27" $tag 0 "0 1"; row "merge=1 ird=27" $tag 8 "0 1"
  setprop $M 0; row "merge=0 ird=27" $tag 0 "0 1"; row "merge=0 ird=27" $tag 8 "0 1"
  setprop $I ""; setprop $M 1
  setprop debug.mesa.panvk.g2.diagnostics 1; setprop debug.mesa.panvk.g2.trace.file $L; setprop debug.mesa.panvk.g2.trace.after.s 100000
  for c in 55 57 58 59; do rm -f $L; touch $L; vt $c $tag 60 0 > /dev/null
    echo "$tag case $c $(grep -h passmerge $L | tail -1 | grep -o 'hold=.*' | cut -c1-200)"; done
  setprop debug.mesa.panvk.g2.diagnostics ""; setprop debug.mesa.panvk.g2.trace.file ""; setprop debug.mesa.panvk.g2.trace.after.s ""
done
