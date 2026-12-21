#!/system/bin/sh
# chain426: where the 1.8 s of creating the decal shader's pipeline go on the tablet (chain425): simpleperf over the
# whole vulkan_fsrun process, exp302 and exp301, no shader cache. Samples in sgtotk/c426. usage: sh chain426.sh
R=/data/local/tmp/mali-g2; S=$R/sm376; C=$R/sgtotk/c426; cd $R; rm -rf $C; mkdir -p $C
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN426_DONE; exit 3; fi
export FSRUN_VS=$S/vary16.spv FSRUN_UBO_b1=$S/cb1_0.bin FSRUN_UBO_b3=$S/cb3_0.bin FSRUN_UBO_b4=$S/cb4_0.bin MESA_SHADER_CACHE_DISABLE=true FSRUN_COMPILE_ONLY=1
for t in exp302 exp301; do
  simpleperf record -e cpu-clock -f 4000 -o $R/perf-c426.data $R/bin/vulkan_fsrun $R/drv/$t/libvulkan_panfrost.so $S/real.spv 64 64 1 97 97 > $C/$t-rec.log 2>&1
  simpleperf report -i $R/perf-c426.data --sort comm,dso --percent-limit 1 2> /dev/null > $C/$t-dso.txt
  simpleperf report -i $R/perf-c426.data --sort tid,comm --percent-limit 1 2> /dev/null > $C/$t-tid.txt
  simpleperf report-sample -i $R/perf-c426.data 2> /dev/null | grep -E 'vaddr_in_file|file:' | gzip -c > $C/$t-samples.txt.gz; rm -f $R/perf-c426.data
  echo "== $t"; grep -E 'Samples|Event count' $C/$t-dso.txt | head -2; grep '%' $C/$t-dso.txt | head -8; grep '%' $C/$t-tid.txt | head -6
done
chmod -R 755 $C
echo CHAIN426_DONE
