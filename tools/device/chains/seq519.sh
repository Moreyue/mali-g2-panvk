#!/system/bin/sh
# Is it the CPU clock that makes frames of Kirby late? System governor, walking, 2 minutes each, two rounds: the default against
# a performance hint session with the busiest threads and a target shorter than the frame (g2.adpf, g2.adpf.threads).
# usage: [WAIT=file:marker] T=exp385 sh seq519.sh
R=/data/local/tmp/mali-g2; cd $R; T=${T:-exp385}; Q=cfg.use_asynchronous_gpu_emulation=true; O=sgtotk/seq519.txt; : > $O
[ -z "$WAIT" ] || until grep -q "${WAIT#*:}" "${WAIT%%:*}" 2> /dev/null; do sleep 5; done; unset WAIT # kb.sh reads it too
[ -s drv/$T/libvulkan_panfrost.so ] && [ -s eden/$T.zip ] || { echo "no $T" >> $O; echo SEQ519_DONE >> $O; exit 2; }
timeout 20 am force-stop com.miHoYo.Yuanshen.nightly; sh edeninst.sh eden/$T.zip $T | grep -E '^[0-9a-f]{32}' >> $O
run() { l=$1; shift; w=0; while [ $(sh touched.sh) -lt 60 ] && [ $w -lt 20 ]; do w=$((w + 1)); sleep 20; done; sleep 20
  sh klong.sh $l 2 $Q "$@" > sgtotk/$l.txt 2>&1; echo "$(date +%T) $l $* done" >> $O; }
for r in 1 2; do
  run long519a$r
  run long519b$r g2.adpf=90 g2.adpf.threads=6
  run long519c$r g2.adpf=120 g2.adpf.threads=6
done
echo SEQ519_DONE >> $O
