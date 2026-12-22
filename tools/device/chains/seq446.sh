#!/system/bin/sh
# exp325: the token of the barrier that ends a command buffer (finish_queries(), waits for LS only) no longer stands for
# fragment work compute still has to wait for. vulkan_vtdep with mrg-war (bin/vulkan_vtdep_mrg): exp324 with everything at
# its default first (mrg-war fails there if the hole is real without pass merging), then exp325 with
# PANVK_G2_PASS_MERGE 0, 1, 3 (mrg-fs, mrg-vb, mrg-img have to fail) and 1 with g2.barrier.skip.pairs=38 (mrg-ringvb,
# mrg-ringfs have to fail), 8 at once, and how many passes went on. Stops at the first fault.
R=/data/local/tmp/mali-g2; cd $R; Q=debug.mesa.panvk.g2.barrier.skip.pairs; new=${1:-exp325}
M=debug.mesa.panvk.g2.pass.merge; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then
  echo busy; echo SEQ446_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() { for p in $(pidof vulkan_vtdep_mrg); do kill -9 $p; done
  for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
  echo "dmesg $(faults)"; echo SEQ446_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
vt() { LD_LIBRARY_PATH=$LV timeout 300 $R/bin/vulkan_vtdep_mrg $R/drv/$drv/libvulkan_panfrost.so ${1:-3} 20000 ${2:-0} 2> /dev/null; }
gate() { [ "$(faults)" = 0 ] || { echo "fault after $1, stop"; dmesg | tail -40 > sgtotk/seq446-dmesg.txt; exit 5; }; }
one() { # label push cut
  o=$(VTDEP_PUSH=$2 vt 3 $3); echo "$drv $1 push=$2 cut=$3: $(echo "$o" | grep RESULT) | $(echo "$o" | grep -v 'bad=0/' | grep -v RESULT | cut -d' ' -f1,2 | tr '\n' ' ' | cut -c1-900)"
  gate "$drv $1 $2 $3"; }
drv=exp324; for many in 0 1 2; do one default 0 $many; done
drv=$new
for v in 0 1 3 1x; do
  setprop $M ${v%x}; [ $v = 1x ] && setprop $Q 38 || setprop $Q ""
  for push in 0 1; do for many in 0 1 2; do one merge=$v $push $many; done; done
done
setprop $Q ""
for v in 0 1; do setprop $M $v; for many in 0 1 2; do
  for i in 1 2 3 4 5 6 7 8; do vt 3 $many > /data/local/tmp/vm$i.txt & done; wait
  echo "$drv merge=$v cut=$many 8 at once: $(cat /data/local/tmp/vm?.txt | grep RESULT | sort | uniq -c | tr '\n' ' ') | $(cat /data/local/tmp/vm?.txt | grep -v 'bad=0/' | grep -v RESULT | cut -d' ' -f1 | sort | uniq -c | tr '\n' ' ')"
  rm -f /data/local/tmp/vm?.txt; gate "8 at once"
done; done
L=$R/sgtotk/seq446-ev.log; rm -f $L; touch $L
setprop debug.mesa.panvk.g2.diagnostics 1; setprop debug.mesa.panvk.g2.trace.file $L; setprop debug.mesa.panvk.g2.trace.after.s 100000
vt 3 | tail -1; grep -h passmerge $L | tail -4 | cut -c1-600; rm -f $L; gate diagnostics
