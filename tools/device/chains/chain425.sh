#!/system/bin/sh
# chain425: exp302's two compiler changes (loop blocks found by walking predecessors instead of |blocks|^2 sweeps;
# the interference scan skips eight dead nodes at a time), which leave every host-replayed binary byte for byte the
# same. (1) Pipeline creation time of TOTK's state-machine decal shader (sm376/real.spv and decal2.spv, the one that
# took 6.7 s to compile on the host) with exp301 and exp302 in turns, three rounds, no shader cache; (2) the decal
# shader's output hash with both; (3) the synthetic regression on exp302. usage: sh chain425.sh
R=/data/local/tmp/mali-g2; S=$R/sm376; D=/storage/emulated/0/Download/panvk-regress; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN425_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
export FSRUN_VS=$S/vary16.spv FSRUN_UBO_b1=$S/cb1_0.bin FSRUN_UBO_b3=$S/cb3_0.bin FSRUN_UBO_b4=$S/cb4_0.bin MESA_SHADER_CACHE_DISABLE=true
up() { cut -d" " -f1 /proc/uptime | tr -d .; } # centiseconds (toybox date has no zero-padded %N)
ct() { s=$(up); FSRUN_COMPILE_ONLY=1 timeout 300 $R/bin/vulkan_fsrun $R/drv/$1/libvulkan_panfrost.so $S/$2.spv 64 64 1 97 97 > /dev/null 2>&1; r=$?; e=$(up); echo "$(( (e - s) * 10 ))ms rc=$r"; }
for k in 1 2 3; do for m in real decal2; do for t in exp301 exp302; do
  echo "round $k $m $t: $(ct $t $m)"; done; done; done
echo "process start only (tiny shader): exp301 $(ct exp301 quad) exp302 $(ct exp302 quad)"
for t in exp301 exp302; do
  echo "$t hash: $(timeout 300 $R/bin/vulkan_fsrun $R/drv/$t/libvulkan_panfrost.so $S/real.spv 512 512 2 97 97 2>&1 | grep -a FSRUN_RESULT | tail -1 | grep -o -E 'hash=[0-9a-fx]*|zero=[0-9]*' | tr '\n' ' ')"; done
[ "$(faults)" = 0 ] || { echo "faults $(faults), stop"; echo CHAIN425_DONE; exit 5; }
REGRESS_SUITES="msaa tiles depthrb" sh regress.sh exp302 > /dev/null 2>&1
echo "exp302 regress pass=$(grep -c PASS $D/exp302.txt) fail=$(grep -c FAIL $D/exp302.txt)"; grep FAIL $D/exp302.txt | head -3
echo "dmesg $(faults)"
echo CHAIN425_DONE
