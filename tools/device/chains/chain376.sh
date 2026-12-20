#!/system/bin/sh
# chain376: exp254's two compiler changes on vulkan_fsrun. (1) fixtures/fsrun_quad.frag and fsrun_deriv.frag:
# zero must equal the size of the target. (2) TOTK's state-machine decal shader with jump tables that reach every case, three sets of uniforms, both
# targets: the same hash with and without the changes. (3) its time per pass. (4) the NIR it compiles to, for the host
# replay. usage: sh chain376.sh <old tag> <new tag>; inputs in sm376/
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c376; S=$R/sm376; G=/sys/class/devfreq/gpufreq_core; DL=/storage/emulated/0/Download
o=$R/drv/${1:?old}/libvulkan_panfrost.so; n=$R/drv/${2:?new}/libvulkan_panfrost.so; v=/vendor/lib64/hw/vulkan.mali.so
cd $R; mkdir -p $C
[ -f $v ] || v=$(ls /vendor/lib64/hw/vulkan.*.so | head -1)
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN376_DONE; exit 3; fi
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq); T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() { pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq; echo "gpu $(cat $G/max_freq) $(cat $G/min_freq) dmesg $(faults)"; echo CHAIN376_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
fsr() { timeout 300 $R/bin/vulkan_fsrun "$@" 2>&1 | grep -a -E 'FSRUN_RESULT|failed|missing' | tail -1 | grep -o -E 'frame_us=[0-9.]*|hash=[0-9a-fx]*|zero=[0-9]*|.*failed.*|.*missing.*' | tr '\n' ' '; }
echo "== 1 quad ops (1920x1080, 16588800 bytes)"
LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64
for t in quad deriv; do
  echo "$t vendor $(LD_LIBRARY_PATH=$LV fsr $v $S/$t.spv 1920 1080 2)"
  echo "$t old $(fsr $o $S/$t.spv 1920 1080 2)"
  echo "$t new quad=0 $(PAN_G2_QUAD_CLPER=0 fsr $n $S/$t.spv 1920 1080 2)"
  echo "$t new $(fsr $n $S/$t.spv 1920 1080 2)"
done
echo "== 2 decal"
export FSRUN_VS=$S/vary16.spv
# The old driver takes 3 s a frame here and sometimes loses the device, so it only runs with OLD=1.
for m in real decal2; do for u in 0 1 2; do
  export FSRUN_UBO_b1=$S/cb1_$u.bin FSRUN_UBO_b3=$S/cb3_$u.bin FSRUN_UBO_b4=$S/cb4_$u.bin
  [ -n "$OLD" ] && echo "$m $u old $(fsr $o $S/$m.spv 512 512 2 97 97)"
  [ -n "$OLD" ] && echo "$m $u new 0/0 $(PAN_G2_SPILL=0 PAN_G2_QUAD_CLPER=0 fsr $n $S/$m.spv 512 512 2 97 97)"
  echo "$m $u new 1/0 $(PAN_G2_QUAD_CLPER=0 fsr $n $S/$m.spv 512 512 2 97 97)"
  echo "$m $u new 1/1 $(fsr $n $S/$m.spv 512 512 2 97 97)"
done; done
echo "== 3 time (979.2 MHz, 512x512)"
sh $R/pinfreq.sh 979200000 120 > /dev/null 2>&1 & sleep 2
export FSRUN_UBO_b1=$S/cb1_0.bin FSRUN_UBO_b3=$S/cb3_0.bin FSRUN_UBO_b4=$S/cb4_0.bin
for k in 1 2; do for p in 1 5; do
  echo "1/0 passes $p $(PAN_G2_QUAD_CLPER=0 FSRUN_PASSES=$p fsr $n $S/real.spv 512 512 10 97 97)"
  echo "1/1 passes $p $(FSRUN_PASSES=$p fsr $n $S/real.spv 512 512 10 97 97)"
done; done
pkill -f pinfreq.sh
echo "== 4 NIR"
rm -rf $DL/panvk-vsdump; mkdir -p $DL/panvk-vsdump; chmod 777 $DL/panvk-vsdump
PANVK_G2_DIAGNOSTICS=1 PANVK_G2_DUMP_FS_MIN=1000 FSRUN_COMPILE_ONLY=1 timeout 300 $R/bin/vulkan_fsrun $n $S/real.spv 64 64 1 97 97 2>&1 | tail -4
cp $DL/panvk-vsdump/*.nir $C/; ls -la $C/*.nir | awk '{print $5, $NF}'; rm -rf $DL/panvk-vsdump
