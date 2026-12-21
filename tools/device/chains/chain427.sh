#!/system/bin/sh
# chain427: exp306 (PANVK_G2_VT_TRACK bit 11, push sets tracked since exp305) through vulkan_vtdep with descriptor sets
# and with push descriptors pushed again before every draw and dispatch (VTDEP_PUSH=1), at the default value, 2274
# (226 + bit 11, alone and with the cut modes) and the negative control skip6; then the 36 regress cases at the
# default and at 2274. usage: sh chain427.sh [tag]
R=/data/local/tmp/mali-g2; cd $R; tag=${1:-exp306}; P=debug.mesa.panvk.g2.vt.track
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN427_DONE; exit 3; fi
for push in 0 1; do
  export VTDEP_PUSH=$push; echo "== VTDEP_PUSH=$push"
  sh chain390.sh $tag "def 2274 2274/1 2274/2 skip6" | grep -v CHAIN390_DONE
done
unset VTDEP_PUSH
O=/storage/emulated/0/Download/panvk-regress
setprop $P ""; sh regress.sh $tag > /dev/null 2>&1; cp $O/$tag.txt $O/$tag-def.txt
echo "regress def: $(grep -c PASS $O/$tag-def.txt) pass, $(grep -c FAIL $O/$tag-def.txt) fail"
setprop $P 2274; sh regress.sh $tag > /dev/null 2>&1; setprop $P ""; cp $O/$tag.txt $O/$tag-2274.txt
echo "regress 2274: $(grep -c PASS $O/$tag-2274.txt) pass, $(grep -c FAIL $O/$tag-2274.txt) fail"
grep FAIL $O/$tag-def.txt $O/$tag-2274.txt | head
echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"
echo CHAIN427_DONE
