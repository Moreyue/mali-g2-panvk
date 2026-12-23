#!/system/bin/sh
# A build with a new profile (same source): short correctness check, CPU of the recording thread against another build (seq523.sh),
# then Kirby for <minutes> under the system's own clocks, walking and turning, Eden's asynchronous GPU emulation on.
# usage: [WAIT=file:marker] sh seq528.sh <tag> <old tag> <minutes> [cfg.key=value | prop=value ...]     results: sgtotk/seq528.txt, sgtotk/long528.txt
R=/data/local/tmp/mali-g2; cd $R; O=sgtotk/seq528.txt; : > $O; P=com.miHoYo.Yuanshen.nightly; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64
if [ -n "$WAIT" ]; then while ! grep -q "${WAIT#*:}" ${WAIT%%:*} 2>/dev/null; do sleep 5; done; unset WAIT; fi
t=$1; old=$2; min=$3; shift 3; timeout 20 am force-stop $P; sleep 3; dmesg -c > /dev/null
echo "$(date +%T) vinput $(LD_LIBRARY_PATH=$LV timeout 300 bin/vulkan_vinput drv/$t/libvulkan_panfrost.so 200 700000 2>&1 | tail -1)" >> $O
echo "$(date +%T) syncfuzz $(sh fz.sh $t 9300000 600 60 2>&1 | tail -1), depth $(sh fz.sh $t 9301000 300 60 SYNCFUZZ_DEPTH=1 SYNCFUZZ_AREA=1 2>&1 | tail -1) dmesg $(dmesg | grep -ciE 'mali.*(fault|error|reset|hang)')" >> $O
if grep -q 'bad=[1-9]' $O; then echo SEQ528_DONE >> $O; exit 1; fi
sh seq523.sh $old $t; grep cp523 sgtotk/seq523.txt >> $O
timeout 20 am force-stop $P; sh edeninst.sh eden/$t.zip $t | grep -E '^[0-9a-f]{32}' >> $O
w=0; while [ $(sh touched.sh) -lt 60 ] && [ $w -lt 20 ]; do w=$((w + 1)); sleep 20; done; sleep 60
rm -f sgtotk/long528.txt; (sh capwatch.sh sgtotk/long528.txt KLONG_DONE > /dev/null 2>&1 &)
sh klong.sh long528 $min cfg.use_asynchronous_gpu_emulation=true "$@" > sgtotk/long528.txt 2>&1
grep -E '^min|dmesg|touched|gone' sgtotk/long528.txt | cut -c1-260 >> $O
echo SEQ528_DONE >> $O
