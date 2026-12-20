#!/system/bin/sh
# chain380: cost per pass of fsrun_quad.frag and fsrun_deriv.frag at 979.2 MHz, vendor against ours. chain376 section 1
# runs them at whatever clock the governor is at, two frames each, so its frame_us says nothing about the shader. The
# difference between 1 and 9 passes leaves out the read-back copy. usage: sh chain380.sh <tag>; inputs in sm376/
R=/data/local/tmp/mali-g2; S=$R/sm376; G=/sys/class/devfreq/gpufreq_core
n=$R/drv/${1:?tag}/libvulkan_panfrost.so; v=/vendor/lib64/hw/vulkan.mali.so; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64
cd $R
[ -f $v ] || v=$(ls /vendor/lib64/hw/vulkan.*.so | head -1)
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN380_DONE; exit 3; fi
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq); T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() { pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq; echo "gpu $(cat $G/max_freq) $(cat $G/min_freq) dmesg $(faults)"; echo CHAIN380_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
fsr() { timeout 120 $R/bin/vulkan_fsrun "$@" 2>&1 | grep -a -E 'FSRUN_RESULT|failed|missing' | tail -1 | grep -o -E 'frame_us=[0-9.]*|min_us=[0-9.]*|zero=[0-9]*|.*failed.*|.*missing.*' | tr '\n' ' '; }
sh $R/pinfreq.sh 979200000 300 > /dev/null 2>&1 & sleep 2
for k in 1 2; do for t in quad deriv; do for p in 1 9; do
  echo "$k $t passes $p vendor $(LD_LIBRARY_PATH=$LV FSRUN_PASSES=$p fsr $v $S/$t.spv 1920 1080 20)"
  echo "$k $t passes $p ours $(FSRUN_PASSES=$p fsr $n $S/$t.spv 1920 1080 20) clk $(cat $G/cur_freq)"
done; done; done
