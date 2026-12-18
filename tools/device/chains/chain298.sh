#!/system/bin/sh
# chain298: tiler iterator idle time per draw inside a pass, ours against vendor (tilescnt.sh, 979.2 MHz).
# chain296 had one draw per pass; here MALI_G2_TILES_DRAWS adds 8 or 32 more.
cd /data/local/tmp/mali-g2; tag=$1
pidof io.github.freefrank.lostodyssey com.totkrecompandroid && { echo "game running"; echo CHAIN298_DONE; exit 1; }
export TILES_W=64 TILES_H=64
run() { # label tag env
  sh tilescnt.sh $1 $2 tiles.frag.spv MALI_G2_TILES_NO_BARRIER=1,$3 100 1000 1
  grep -E "median|fail|hash" tilescnt-$1.out | tail -3 | cut -c1-300
  mkdir -p t298; mv /storage/emulated/0/Download/panvk-totk/$1-cnt.* t298/
}
for r in 1 2; do for d in 0 8 32; do
  run t298-o-d$d-$r $tag MALI_G2_TILES_DRAWS=$d
  run t298-p-d$d-$r $tag MALI_G2_TILES_DRAWS=$d,PAN_G2_BDA_PUSH=0,PAN_G2_UBO_PUSH=0
  run t298-v-d$d-$r vendor MALI_G2_TILES_DRAWS=$d
done; done
cat /sys/class/devfreq/gpufreq_core/max_freq /sys/class/devfreq/gpufreq_core/min_freq
echo "dmesg $(dmesg | grep -ciE 'mali.*(fault|fatal|hang)')"
echo CHAIN298_DONE
