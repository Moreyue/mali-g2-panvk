#!/system/bin/sh
# chain296: cost per render pass, ours against vendor, with counters (tilescnt.sh, 979.2 MHz)
cd /data/local/tmp/mali-g2; tag=$1
pidof io.github.freefrank.lostodyssey com.totkrecompandroid && { echo "game running"; echo CHAIN296_DONE; exit 1; }
export TILES_W=64 TILES_H=64
for r in 1 2; do for t in $tag vendor; do for b in 0 1; do
  e=A=1; [ $b = 1 ] && e=MALI_G2_TILES_NO_BARRIER=1
  l=t296-$t-nb$b-$r
  sh tilescnt.sh $l $t tiles.frag.spv $e 600 1000 1
  grep -E "median|fail|hash" tilescnt-$l.out | tail -3 | cut -c1-300
  mkdir -p t296; mv /storage/emulated/0/Download/panvk-totk/$l-cnt.* t296/
done; done; done
cat /sys/class/devfreq/gpufreq_core/max_freq /sys/class/devfreq/gpufreq_core/min_freq
echo "dmesg $(dmesg | grep -ciE 'mali.*(fault|fatal|hang)')"
echo CHAIN296_DONE
