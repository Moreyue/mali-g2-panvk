#!/system/bin/sh
# Once for a driver about to be recommended: everything synthetic (short; [SYN=0] leaves it out), gates.sh ([GATES=0]), then it goes into Eden and other games than
# Kirby run two minutes each with colour targets compressed (the default) and not (afbc.storage=0), with stills; last Kirby on the tablet that is warm by then.
# usage: [GAMES="poke lal dogs"] [KMIN=10] sh seq571.sh <tag> <package name for Eden>     results: sgtotk/seq571.txt, stills sgtotk/krun/g571-*.png
R=/data/local/tmp/mali-g2; cd $R; t=$1; n=$2; O=sgtotk/seq571.txt; : > $O; P=com.miHoYo.Yuanshen.nightly; S=/storage/emulated/0/mali-g2-sync/drv; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64
say() { echo "$(date +%T) $*" >> $O; }
D=drv/$t/libvulkan_panfrost.so; timeout 20 am force-stop $P; sleep 3; dmesg -c > /dev/null
run() { l=$1; shift; say "$l: $(env LD_LIBRARY_PATH=$LV "$@" 2>&1 | tail -1)"; }
if [ "$SYN" != 0 ]; then
  run layer timeout 300 bin/vulkan_layer $D 200 1000; run bigtiler timeout 900 bin/vulkan_bigtiler $D 2; run alias timeout 100 bin/vulkan_alias $D
  for s in 1 2; do run "afbcsto seed $s" timeout 300 bin/vulkan_afbcsto $D $s; run "afbcsto, sets written on another thread, seed $s" AFBCSTO_THREAD=1 PANVK_G2_AFBC_STORAGE=2 timeout 300 bin/vulkan_afbcsto $D $s; done
  sh seq526.sh $t 9300000 60; grep -vE '^#### control' sgtotk/seq526.txt >> $O; fi
[ "$GATES" = 0 ] || { REGRESS=1 sh gates.sh $t > sgtotk/gates571.txt 2>&1; grep -E '^(queries|alias|skip6|early6|regress|wrong|dmesg|fault|busy)' sgtotk/gates571.txt | cut -c1-240 >> $O; }
cp $S/$t.zip eden/$n.zip; sh edenfinal.sh eden/$n.zip | head -1 >> $O
game() { unset LOADS; case $1 in
  poke) export ROM=pokemon-bd.xci SAVE=0100000011D90000 FIRST="A wait:6 A wait:25 stick:0:1:0.5" LOOP="stick:1:0:1.5 stick:-1:0:1.5";;
  lal) export ROM=live-a-live.nsp SAVE=0100CF801776C000 LOADS=50 LOOP="stick:1:0:2 stick:-1:0:2 wait:2"
    export FIRST="A wait:15 A wait:9 A wait:4 A wait:8 A wait:3 A wait:12 A wait:6 A wait:6 A wait:6 UP wait:1 A wait:34";;
  dogs) export ROM=metal-dogs.nsp SAVE=0100A6E01681C000 LOOP="stick:1:0:3 stick:0:1:3 stick:-1:0:3 stick:0:-1:3"
    export FIRST="A wait:4 A wait:4 A wait:25 A wait:2 A wait:2 hold:B:6 A wait:1 A wait:1 A wait:1 A wait:1 A wait:1 A wait:1 A wait:1 A wait:1 wait:4";; esac; }
quiet() { w=0; while [ $(sh touched.sh) -lt 60 ] && [ $w -lt 20 ]; do w=$((w + 1)); sleep 20; done; }
for g in ${GAMES-poke lal dogs}; do game $g; for a in 3 0; do quiet; say "== $g afbc.storage=$a"
  ROUTE=1 sh klong.sh g571-$g-$a 2 g2.afbc.storage=$a 2>&1 | grep -vE 'record' | cut -c1-240 >> $O; sleep 10; done; done
unset ROM SAVE LOADS FIRST LOOP; quiet; say "== Kirby"; sh klong.sh s571 ${KMIN:-10} 2>&1 | cut -c1-240 >> $O
echo SEQ571_DONE >> $O
