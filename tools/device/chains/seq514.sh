#!/system/bin/sh
# After seq511.sh: the way through the stage once more, now with its shaders in the cache, then the synthetic checks a build
# has to pass before gates.sh (vq.sh, compressed targets with storage usage).
# usage: [WAIT=file:marker] T=exp381 sh seq514.sh; needs drv/$T and eden/$T.zip.
R=/data/local/tmp/mali-g2; cd $R; T=${T:-exp381}; Q=cfg.use_asynchronous_gpu_emulation=true; O=sgtotk/seq514.txt; : > $O
[ -z "$WAIT" ] || until grep -q "${WAIT#*:}" "${WAIT%%:*}" 2> /dev/null; do sleep 5; done; unset WAIT # kb.sh reads it too
[ -s drv/$T/libvulkan_panfrost.so ] && [ -s eden/$T.zip ] || { echo "no $T" >> $O; echo SEQ514_DONE >> $O; exit 2; }
say() { echo "$(date +%T) $*" >> $O; }
timeout 20 am force-stop com.miHoYo.Yuanshen.nightly; sh edeninst.sh eden/$T.zip $T | grep -E '^[0-9a-f]{32}' >> $O
ROUTE=1 sh klong.sh route514 8 $Q > sgtotk/route514.txt 2>&1; say "route514 $(grep -c '^min' sgtotk/route514.txt) minutes"
sh vq.sh $T > sgtotk/vq514.txt 2>&1; say "vq $(grep -E '^bad=' sgtotk/vq514.txt)"
for m in 0 1 2 3; do say "afbcsto $m $(PANVK_G2_AFBC_STORAGE=$m LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64 timeout 300 bin/vulkan_afbcsto drv/$T/libvulkan_panfrost.so 2> /dev/null | tail -1)"; done
echo SEQ514_DONE >> $O
