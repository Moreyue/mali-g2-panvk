# linuxdef-sync.sh <Android lib>: short checks with the defaults the Linux build has
R=/data/local/tmp/mali-g2; cd $R; L=$1; export LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64
export PANVK_G2_IND_FAU=1 PANVK_G2_FILL_CS=1 PAN_G2_QUAD_CLPER=7 PAN_G2_LATENCY=${LAT:-96} PANVK_KBASE_GROUP_PRIORITY=2 PANVK_G2_XFB=1 PANVK_G2_ROBUST_IMAGE2=1
f0=$(dmesg | grep -ciE "page fault|gpu reset|soft.reset|CS FATAL|FATAL_CS")
t() { n=$1; shift; o=$(timeout ${T:-200} "$@" 2>&1); echo "$n: $(echo "$o" | grep -E "RESULT|bad|wrong|fail|ok" | tail -${K:-1} | cut -c1-200)"; }
t "fuzz" bin/vulkan_syncfuzz $L 1 1500
SYNCFUZZ_SMALLFILL=1 t "fuzz small fill" bin/vulkan_syncfuzz $L 5001 1500
SYNCFUZZ_SMALLFILL=1 SYNCFUZZ_SECONDARY=1 SYNCFUZZ_REPEAT=1 t "fuzz small fill, secondary, repeat" bin/vulkan_syncfuzz $L 9001 1000
SYNCFUZZ_SMALLFILL=1 SYNCFUZZ_DEPTH=1 SYNCFUZZ_RESET=1 t "fuzz small fill, depth, reset" bin/vulkan_syncfuzz $L 12001 1000
PANVK_G2_BARRIER_SKIP=6 t "fuzz, barriers skipped (has to be wrong)" bin/vulkan_syncfuzz $L 1 100
for c in 0 1; do for r in 0 2; do [ $c = 1 ] && export VINPUT_COUNT=1 || unset VINPUT_COUNT; PANVK_G2_RECORD_THREAD=$r t "vinput count=$c record=$r" bin/vulkan_vinput $L 60 $((1+c*100+r)); done; done
echo "gpu errors in dmesg: $(( $(dmesg | grep -ciE "page fault|gpu reset|soft.reset|CS FATAL|FATAL_CS") - f0 ))"; echo SYN_DONE
