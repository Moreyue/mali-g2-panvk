#!/system/bin/sh
# Which thread a late frame of Kirby waits for (scheduler trace + g2.pass.prof cpu marks, tools/analysis/lateframes.py), then the
# tiler heap test (vulkan_bigtiler) with the vertex queue waiting and not, merged passes and not.
# usage: [WAIT=file:marker] T=exp385 sh seq517.sh
R=/data/local/tmp/mali-g2; cd $R; T=${T:-exp385}; Q=cfg.use_asynchronous_gpu_emulation=true; O=sgtotk/seq517.txt; : > $O
[ -z "$WAIT" ] || until grep -q "${WAIT#*:}" "${WAIT%%:*}" 2> /dev/null; do sleep 5; done; unset WAIT # kb.sh reads it too
[ -s drv/$T/libvulkan_panfrost.so ] && [ -s eden/$T.zip ] || { echo "no $T" >> $O; echo SEQ517_DONE >> $O; exit 2; }
say() { echo "$(date +%T) $*" >> $O; }
P=com.miHoYo.Yuanshen.nightly; timeout 20 am force-stop $P; sh edeninst.sh eden/$T.zip $T | grep -E '^[0-9a-f]{32}' >> $O
W="stick:0:-1:3 stick:1:0:3 stick:0:1:3 stick:-1:0:3 rstick:1:0:4 rstick:-1:0:4 stick:0:-1:3 stick:1:0:3 stick:0:1:3 stick:-1:0:3"
SCHED=8 STEPS="$W" sh kdiag2.sh d517w $Q g2.pass.prof=1 > sgtotk/d517w.txt 2>&1; say "d517w $(grep -m1 averageFPS sgtotk/d517w.txt)"
SCHED=8 sh kdiag2.sh d517s $Q g2.pass.prof=1 > sgtotk/d517s.txt 2>&1; say "d517s $(grep -m1 averageFPS sgtotk/d517s.txt)"
timeout 20 am force-stop $P; sleep 3; D=drv/$T/libvulkan_panfrost.so
bt() { n=$1; shift; d0=$(dmesg | grep -ciE 'mali.*(fault|hang|reset)'); r=$(env "$@" timeout 400 bin/vulkan_bigtiler $D 3 2>&1 | tail -3 | tr '\n' ' '); say "bigtiler $n: $r dmesg $(($(dmesg | grep -ciE 'mali.*(fault|hang|reset)') - d0))"; }
bt plain PANVK_G2_VT_ASYNC=0 PANVK_G2_INV_LAZY=0 PANVK_G2_PASS_MERGE=0
bt merge PANVK_G2_VT_ASYNC=0 PANVK_G2_INV_LAZY=0
bt async PANVK_G2_PASS_MERGE=0
bt default A=1
echo SEQ517_DONE >> $O
