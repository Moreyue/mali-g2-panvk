#!/system/bin/sh
# Does it help Kirby to keep Eden's recording thread (VulkanWorker) off the little cores? Five busy threads share cpu4-7, and the
# scheduler puts this one on cpu0-3 a third of the time. Clock limits as after some minutes of play, walking, 2 minutes each.
# usage: sh seq525.sh <tag>     results: sgtotk/seq525.txt, sgtotk/long525*.txt (tools/analysis/klongsum.py)
R=/data/local/tmp/mali-g2; cd $R; O=sgtotk/seq525.txt; : > $O; P=com.miHoYo.Yuanshen.nightly
timeout 20 am force-stop $P; sh edeninst.sh eden/$1.zip $1 | grep -E '^[0-9a-f]{32}' >> $O
run() { l=long525$1; w=0; while [ $(sh touched.sh) -lt 60 ] && [ $w -lt 20 ]; do w=$((w + 1)); sleep 20; done; sleep 15
  CAP=1968000 CAP8=2044800 WATCH=VulkanWorker AFF=$2 sh ecfg.sh -- sh klong.sh $l 2 cfg.use_asynchronous_gpu_emulation=true > sgtotk/$l.txt 2>&1
  echo "$(date +%T) $l ${2:-default} $(grep 'on cpu' sgtotk/$l.txt) $(grep -oE 'min [0-9]: fps [0-9.]+' sgtotk/$l.txt | tr '\n' ' ')" >> $O; }
run a1; run b1 VulkanWorker=300; run c1 VulkanWorker=3f0
run c2 VulkanWorker=3f0; run b2 VulkanWorker=300; run a2
echo SEQ525_DONE >> $O
