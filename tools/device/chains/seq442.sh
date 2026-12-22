#!/system/bin/sh
# After seq441: price pass merging with mprice.sh (vulkan_tiles box draws, 128 passes against one pass) on exp322 and
# the vendor driver.
R=/data/local/tmp/mali-g2; cd $R
until grep -q SEQ441_DONE sgtotk/seq441.txt; do sleep 60; done
sleep 20
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then
  echo busy; echo SEQ442_DONE; exit 3
fi
sh mprice.sh exp322 vendor
echo "dmesg $(dmesg | grep -i -c -E 'page fault|device lost|gpu reset|CS FATAL')"
echo SEQ442_DONE
