#!/system/bin/sh
# Kirby on the system governor, which lets the GPU get to 90-95% busy before it raises the clock: do more frames in flight
# or a performance hint session absorb the frames that take longer? Two minutes standing and walking for each, twice.
# First the event log of a scene (d515): why passes that sample their own attachments end jobs.
# usage: T=exp382 sh seq515.sh; needs drv/$T and eden/$T.zip.   PC: tools/analysis/klongsum.py
R=/data/local/tmp/mali-g2; cd $R; T=${T:-exp382}; Q=cfg.use_asynchronous_gpu_emulation=true; O=sgtotk/seq515.txt; : > $O
[ -s drv/$T/libvulkan_panfrost.so ] && [ -s eden/$T.zip ] || { echo "no $T" >> $O; echo SEQ515_DONE >> $O; exit 2; }
say() { echo "$(date +%T) $*" >> $O; }
timeout 20 am force-stop com.miHoYo.Yuanshen.nightly; sh edeninst.sh eden/$T.zip $T | grep -E '^[0-9a-f]{32}' >> $O
PIN=1 sh kdiag2.sh d515 $Q g2.pass.prof=1 g2.trace.after.s=88 > sgtotk/d515.txt 2>&1; say "d515 $(grep -m1 averageFPS sgtotk/d515.txt) selfread $(grep -c selfread sgtotk/krun/d515-ev.log)"
run() { l=$1; shift; sh klong.sh $l 2 $Q "$@" > sgtotk/$l.txt 2>&1; say "$l $* $(grep -c '^min' sgtotk/$l.txt) minutes"; sleep 20; }
for r in 1 2; do
  run long515a$r
  run long515b$r kbase.inflight.frames=3
  run long515c$r g2.adpf=60
  run long515d$r kbase.inflight.frames=3 g2.adpf=60
done
echo SEQ515_DONE >> $O
