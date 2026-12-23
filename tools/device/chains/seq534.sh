#!/system/bin/sh
# Everything synthetic on a new build, then the old crash with asynchronous GPU emulation: Pokemon on exp303 (has no message about overlong push
# sets, only a crash would show) and on the build, then longer runs of the build in other games. About 25 + 70 minutes.
# usage: [SYN=0] [SOAK=0] sh seq534.sh <tag>     results: sgtotk/seq534.txt, sgtotk/seq526.txt, sgtotk/soak534*.txt
R=/data/local/tmp/mali-g2; cd $R; t=$1; O=sgtotk/seq534.txt; : > $O; P=com.miHoYo.Yuanshen.nightly; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64
while ps -A -o ARGS | grep -qE "^sh (seqrep|lfix|ltry|seq532|seq533).sh"; do sleep 5; done
D=drv/$t/libvulkan_panfrost.so
if [ "$SYN" != 0 ]; then
  timeout 20 am force-stop $P; sleep 3; T0=$(date '+%m-%d %H:%M:%S.000')
  echo "layer $(LD_LIBRARY_PATH=$LV timeout 300 bin/vulkan_layerd $D 500 1000 2>&1 | tail -1)" >> $O
  echo "bigtiler $(LD_LIBRARY_PATH=$LV timeout 900 bin/vulkan_bigtiler $D 2 2>&1 | tail -1)" >> $O
  echo "alias $(LD_LIBRARY_PATH=$LV timeout 100 bin/vulkan_alias $D 2>&1 | tail -1)" >> $O
  for a in 0 1 2 3; do for s in 1 2; do echo "afbcsto $a seed $s: $(LD_LIBRARY_PATH=$LV PANVK_G2_AFBC_STORAGE=$a PANVK_G2_RECORD_THREAD=$((a ? 0 : 8)) timeout 300 bin/vulkan_afbcsto $D $s 2>&1 | tail -1)" >> $O; done; done
  sh seq526.sh $t; cat sgtotk/seq526.txt >> $O; fi
[ "$SOAK" = 0 ] && { echo SEQ534_DONE >> $O; exit; }
soak() { d=$1; l=soak534$2; shift 2; w=0; while [ $(sh touched.sh) -lt 60 ] && [ $w -lt 20 ]; do w=$((w + 1)); sleep 20; done
  sh edeninst.sh eden/$d.zip $d > /dev/null; T0=$(date '+%m-%d %H:%M:%S.000')
  sh esoak.sh $l "$@" cfg.use_asynchronous_gpu_emulation=true cfg.async_presentation=true > sgtotk/$l.txt 2>&1
  echo "$(date +%T) $l $d: minutes $(grep -c '^min' sgtotk/$l.txt), $(grep -iE 'gone|signal|dmesg' sgtotk/$l.txt | tr '\n' ' ' | cut -c1-300), push sets over 32: $(logcat -d -T "$T0" | grep -c 'MESA *: panvk g2: push set with')" >> $O; }
PF="A wait:6 A wait:25 stick:0:1:0.5"; PL="stick:1:0:1.5 stick:-1:0:1.5"
[ -s eden/exp303.zip ] || cp /storage/emulated/0/mali-g2-sync/drv/exp303.zip eden/
soak exp303 p303 pokemon-bd.xci 0100000011D90000 12 "$PF" "$PL"
soak $t pnew pokemon-bd.xci 0100000011D90000 25 "$PF" "$PL"
soak $t dogs metal-dogs.nsp 0100A6E01681C000 12 "A wait:4 A wait:4 A wait:25 A wait:2 A wait:2 hold:B:6 A wait:1 A wait:1 A wait:1 A wait:1 A wait:1 A wait:1 A wait:1 A wait:1 wait:4" "stick:1:0:3 stick:0:1:3 stick:-1:0:3 stick:0:-1:3"
echo SEQ534_DONE >> $O
