#!/system/bin/sh
# exp324, PANVK_G2_PASS_MERGE (render passes that go on with the fragment job of the one before). Synthetic only:
# vulkan_vtdep with the mrg cases (bin/vulkan_vtdep_mrg) with the knob at 0, 1, 3 (compute does not know about the held
# job: mrg-fs, mrg-vb and mrg-img have to fail) and 1 with g2.barrier.skip.pairs=38 (nothing waits for compute:
# mrg-ringvb and mrg-ringfs have to fail), then how many passes went on, then what a pass costs (mprice.sh) at 0 and 1.
# Stops at the first fault. Starts once seq443 is done.
R=/data/local/tmp/mali-g2; cd $R; N=$R/drv/exp324/libvulkan_panfrost.so; Q=debug.mesa.panvk.g2.barrier.skip.pairs
M=debug.mesa.panvk.g2.pass.merge; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64
while ! grep -q SEQ443_DONE sgtotk/seq443.txt; do sleep 5; done
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then
  echo busy; echo SEQ444_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() { for p in $(pidof vulkan_vtdep_mrg); do kill -9 $p; done
  for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
  echo "dmesg $(faults)"; echo SEQ444_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
vt() { LD_LIBRARY_PATH=$LV timeout 300 $R/bin/vulkan_vtdep_mrg $N ${1:-3} 20000 ${2:-0} 2>&1; }
gate() { [ "$(faults)" = 0 ] || { echo "fault after $1, stop"; dmesg | tail -40 > sgtotk/seq444-dmesg.txt; exit 5; }; }
for v in 0 1 3 1x; do
  setprop $M ${v%x}; [ $v = 1x ] && setprop $Q 38 || setprop $Q ""
  for push in 0 1; do for many in 0 1 2; do
    o=$(VTDEP_PUSH=$push vt 3 $many)
    echo "merge=$v push=$push cut=$many: $(echo "$o" | grep RESULT) | $(echo "$o" | grep -v 'bad=0/' | grep -v RESULT | cut -d' ' -f1,2 | tr '\n' ' ' | cut -c1-600)"
    gate "merge=$v push=$push cut=$many"
  done; done
done
setprop $Q ""; setprop $M 1
for i in 1 2 3 4 5 6 7 8; do vt 3 > /data/local/tmp/vm$i.txt & done; wait
echo "merge=1 8 at once: $(cat /data/local/tmp/vm?.txt | grep RESULT | sort | uniq -c | tr '\n' ' ') | $(cat /data/local/tmp/vm?.txt | grep -v 'bad=0/' | grep -v RESULT | cut -d' ' -f1 | sort | uniq -c | tr '\n' ' ')"
rm -f /data/local/tmp/vm?.txt; gate "8 at once"
L=$R/sgtotk/seq444-ev.log; rm -f $L; touch $L
setprop debug.mesa.panvk.g2.diagnostics 1; setprop debug.mesa.panvk.g2.trace.file $L; setprop debug.mesa.panvk.g2.trace.after.s 100000
vt 3 | tail -1; grep -h passmerge $L | tail -4 | cut -c1-600; rm -f $L; gate diagnostics
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
for v in 0 1; do setprop $M $v; echo "== mprice, merge=$v"; sh mprice.sh exp324; gate "mprice $v"; done
