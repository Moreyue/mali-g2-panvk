#!/system/bin/sh
# Correctness of a new build: random vertex input (vulkan_vinput), the barrier cases (vq.sh), random synchronization (fzn.sh). About 25 min.
# usage: [WAIT=file:marker] [BAD=<tag that has to fail vinput>] sh seq526.sh <tag> [first seed] [programs a mode]     results: sgtotk/seq526.txt
R=/data/local/tmp/mali-g2; cd $R; O=sgtotk/seq526.txt; : > $O; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64
if [ -n "$WAIT" ]; then while ! grep -q "${WAIT#*:}" ${WAIT%%:*} 2>/dev/null; do sleep 5; done; unset WAIT; fi
timeout 20 am force-stop com.miHoYo.Yuanshen.nightly; timeout 20 am force-stop com.totkrecompandroid; sleep 3; dmesg -c > /dev/null
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence|qi_utils' | grep -ciE 'page fault|device lost|gpu reset|soft.reset|CS FATAL|FATAL_CS|mali.*(fault|error|reset|hang)'; }
vin() { l=$1; shift; echo "$(date +%T) vinput $l: $(LD_LIBRARY_PATH=$LV timeout 600 bin/vulkan_vinput "$@" 2>&1 | tail -3 | tr '\n' ' ') dmesg $(faults)" >> $O; }
[ -n "$BAD" ] && { vin "$BAD (has to be wrong)" drv/$BAD/libvulkan_panfrost.so 5 1; dmesg -c > /dev/null; }
vin "$1" drv/$1/libvulkan_panfrost.so 300 1
vin "$1 long" drv/$1/libvulkan_panfrost.so 100 5000 2000
if grep -q "vinput $1.*bad=[1-9]" $O; then echo SEQ526_DONE >> $O; exit 1; fi
sh vq.sh $1 > sgtotk/vq-$1.txt 2>&1; echo "$(date +%T) vq $(tail -2 sgtotk/vq-$1.txt | tr '\n' ' ')" >> $O
T=$1 S=${2:-9200000} N=${3:-300} sh fzn.sh > /dev/null 2>&1
awk '/^####/ {if (m) print m ": no result"; m=$0} /^SYNCFUZZ_RESULT/ {print m ": " $0; m=""} END {if (m) print m ": no result"}' sgtotk/fz/$1.txt >> $O
echo "$(date +%T) dmesg $(faults), wrong modes: $(grep '^####' $O | grep -v '^#### control' | grep -vc ' bad=0$')" >> $O
echo SEQ526_DONE >> $O
