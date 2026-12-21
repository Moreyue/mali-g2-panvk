#!/system/bin/sh
# seq432: after seq431 (chain428 done), Kirby CPU profiles on exp310 as installed in Eden's slot (kprof.sh): 2274,
# 226 (the default) and 2274 with the record thread (2), after an ABAB pricing of skip.pairs=64 at 2274; then the fill cases of vulkan_vtdep under skip6, listed in
# full (chain430 cut the lines). Eden is left stopped with no debug props; the user's driver is put back by hand.
# usage: nohup sh seq432.sh > sgtotk/seq432.txt 2>&1 &
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64; cd $R
while pgrep -f '^sh (seq431|chain428|chain386|k310)' > /dev/null; do sleep 30; done
grep -q SEQ431_DONE sgtotk/c428.txt || { echo "seq431 did not finish"; echo SEQ432_DONE; exit 2; }
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid > /dev/null; then echo busy; echo SEQ432_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() { pkill -f 'simpleperf record'; for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
  timeout 20 am force-stop $P; echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo "dmesg $(faults)"; echo SEQ432_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
md5sum /data/data/$P/files/gpu_driver/libvulkan_panfrost.so
# Pricing, unsafe: at 2274 the compute subqueue also skips its wait on the vertex/tiler one (skip.pairs 64), so the
# buffer copy between passes no longer waits for the tiling of the pass before; ABAB.
for r in "k432-a g2.vt.track=2274" "k432-p64a g2.vt.track=2274 g2.barrier.skip.pairs=64" "k432-b g2.vt.track=2274" \
         "k432-p64b g2.vt.track=2274 g2.barrier.skip.pairs=64"; do sh krun.sh $r || { echo "krun stopped ($?)"; exit 5; }; sleep 20; done
for r in "k432-2274 3 g2.vt.track=2274" "k432-226 3" "k432-rt2 4 g2.vt.track=2274 g2.record.thread=2"; do
  sh kprof.sh $r || { echo "kprof stopped ($?)"; exit 5; }; sleep 15; done
timeout 20 am force-stop $P; sleep 3
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
setprop debug.mesa.panvk.g2.vt.track 2; setprop debug.mesa.panvk.g2.barrier.skip.pairs 6
echo "skip6 fill cases:"; LD_LIBRARY_PATH=$LV timeout 300 bin/vulkan_vtdep drv/exp310/libvulkan_panfrost.so 6 20000 0 2> /dev/null | grep -E 'fill|RESULT'
setprop debug.mesa.panvk.g2.vt.track ""; setprop debug.mesa.panvk.g2.barrier.skip.pairs ""
echo "def fill cases:"; LD_LIBRARY_PATH=$LV timeout 300 bin/vulkan_vtdep drv/exp310/libvulkan_panfrost.so 6 20000 0 2> /dev/null | grep -E 'fill|RESULT'
