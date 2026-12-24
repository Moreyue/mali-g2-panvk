#!/system/bin/sh
# After seq569.sh, on the driver it installed and a tablet still warm: what the larger limit for merged passes is worth
# (pwrab.sh), whether a utilization clamp brings Eden's recording thread onto cpu8-9 (kuclamp.sh); then the build whose
# uncompressed copies get memory on demand: its test and the memory Kirby takes; then counts for the build's profile (kpgo.sh).
# usage: [BAD=<tag of a build that takes the writing thread for the recording one: exp410>] sh seq570.sh <tag> <package name for Eden> <tag built with PGO=generate>     results: sgtotk/seq570.txt, sgtotk/pgo
R=/data/local/tmp/mali-g2; cd $R; t=$1; n=$2; g=$3; O=sgtotk/seq570.txt; : > $O; P=com.miHoYo.Yuanshen.nightly; S=/storage/emulated/0/mali-g2-sync/drv
say() { echo "$*" >> $O; }
MIN=${MIN:-2} sh pwrab.sh m570 - g2.merge.mb=0 - g2.merge.mb=0; grep -E '^####|^min|charger|dmesg' sgtotk/m570.txt | cut -c1-240 >> $O
CAP=1804800 CAP8=1497600 sh ecfg.sh -- sh kuclamp.sh u570 VulkanWorker:1024 VulkanWorker:1024:300 >> $O 2>&1
timeout 20 am force-stop $P; sleep 3; D=drv/$t/libvulkan_panfrost.so; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64; dmesg -c > /dev/null
for m in 2 3; do for s in 1 2 3; do T0=$(date '+%m-%d %H:%M:%S.000'); r=$(LD_LIBRARY_PATH=$LV PANVK_G2_AFBC_STORAGE=$m timeout 300 bin/vulkan_afbcsto $D $s 2>&1 | tail -1)
  say "afbcsto mode $m seed $s: $r | decompressed $(logcat -d -T "$T0" | grep -c 'no longer compressed'), in a pass $(logcat -d -T "$T0" | grep -c 'in a render pass)')"; done; done
for s in 1 2; do say "afbcsto, sets written on another thread, seed $s: $(LD_LIBRARY_PATH=$LV AFBCSTO_THREAD=1 PANVK_G2_AFBC_STORAGE=2 timeout 300 bin/vulkan_afbcsto $D $s 2>&1 | tail -1)"; done
[ -z "$BAD" ] || say "the same on $BAD, must go wrong: $(LD_LIBRARY_PATH=$LV AFBCSTO_THREAD=1 PANVK_G2_AFBC_STORAGE=2 timeout 300 bin/vulkan_afbcsto drv/$BAD/libvulkan_panfrost.so 1 2>&1 | tail -1)"
say "afbcsto mode 1: $(LD_LIBRARY_PATH=$LV PANVK_G2_AFBC_STORAGE=1 timeout 300 bin/vulkan_afbcsto $D 1 2>&1 | tail -1)"
say "alias $(LD_LIBRARY_PATH=$LV timeout 100 bin/vulkan_alias $D 2>&1 | tail -1)"; say "dmesg $(dmesg | grep -ciE 'page fault|gpu reset|CS FATAL|FATAL_CS|timed out')"
cp $S/$t.zip eden/$n.zip; sh edenfinal.sh eden/$n.zip | head -1 >> $O
(sleep 100; p=$(pidof $P); say "memory: $(grep -E 'VmRSS|RssAnon' /proc/$p/status | tr -s '\t ' ' ' | tr '\n' ' ') gpu $(cat /sys/kernel/debug/mali0/gpu_memory 2> /dev/null | grep -i $p | head -1) $(grep MemAvail /proc/meminfo)") &
sh klong.sh s570 2 2>&1 | cut -c1-240 >> $O; wait
STEPS=wait:3 sh kdiag2.sh i570 > sgtotk/i570.txt 2>&1; grep -o 'image fmt=.*' sgtotk/krun/i570-load.log | sort | uniq -c | sort -rn > sgtotk/images570.txt # which colour targets are still not compressed?
[ -s $S/$g.zip ] && { cp $S/$g.zip eden/$g.zip; sh edeninst.sh eden/$g.zip $g | grep -E '^[0-9a-f]{32}' >> $O; sh kpgo.sh kirby570 > sgtotk/kpgo.txt 2>&1; tail -4 sgtotk/kpgo.txt >> $O; rm -f eden/$g.zip /storage/emulated/0/Android/data/$P/files/gpu_drivers/$g.zip; sh edeninst.sh eden/$n.zip $n | grep -E '^[0-9a-f]{32}' >> $O; }
echo SEQ570_DONE >> $O
