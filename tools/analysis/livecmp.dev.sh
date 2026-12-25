# live3.dev.sh <slot> <seconds a side> <rounds> <value a> <value b>...: like live.dev2.sh, with whole-GPU counters of every side
# root; the game runs with PANVK_G2_LIVE=.../tmp/exp/live. Prints a tar.gz: unpack it for tools/analysis/livecmp.py
F=/data/data/com.droiddeck.launcher/files/linuxfs/tmp/exp/live; s=$1; d=$2; n=$3; shift 3; O=/data/local/tmp/lv; rm -rf $O; mkdir $O
put() { v=$1; [ $v = off ] && v=-1; [ $v -lt 0 ] && v=$((v+4294967296)); printf "\\x$(printf %02x $((v&255)))\\x$(printf %02x $((v>>8&255)))\\x$(printf %02x $((v>>16&255)))\\x$(printf %02x $((v>>24&255)))" | dd of=$F bs=4 seek=$s conv=notrunc 2>/dev/null; }
cd /sys/kernel/tracing; echo 0 > tracing_on; echo 8192 > buffer_size_kb; echo > trace
E="events/dma_fence/dma_fence_signaled events/dma_fence/dma_fence_init"
for e in $E; do echo 1 > $e/enable; done; echo 1 > tracing_on
i=0; while [ $i -lt $n ]; do for v in "$@"; do put $v; sleep 0.5; echo "live $v" > trace_marker; /data/local/tmp/mali-g2/bin/counter_timeline 10000 $((d*1000)) > $O/$i.$v 2>/dev/null; echo "live end" > trace_marker; done; i=$((i+1)); done
put off; echo 0 > tracing_on; for e in $E; do echo 0 > $e/enable; done
grep -E "kcpu|live " trace | grep -vE "RenderThread|Thread-[0-9]+" > $O/fence; echo > trace; echo 7 > buffer_size_kb
cd $O; tar -czf - *
