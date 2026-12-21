#!/system/bin/sh
# chain409: the synthetic part of chain371 for a driver going into TOTKDroid's slot (exp292: no regression run since
# exp259). vulkan_order, the lost-group case, hostimport, vtdep, then the regression with the depth read-back cases.
# usage: sh chain409.sh <tag>
R=/data/local/tmp/mali-g2; DL=/storage/emulated/0/Download; D=$DL/panvk-regress
cd $R; tag=${1:?tag}; N=$R/drv/$tag/libvulkan_panfrost.so; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null || pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN409_DONE; exit 3; fi
[ -s $N ] || { echo "no driver"; echo CHAIN409_DONE; exit 2; }
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() { for p in $(pidof vulkan_unatt vulkan_vtdep vulkan_order vulkan_tiles vulkan_msaa vulkan_hostimport); do kill -9 $p; done
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo "dmesg $(faults)"; echo CHAIN409_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
f0=$(faults); echo "faults before $f0"
LD_LIBRARY_PATH=$LV timeout 60 $R/bin/vulkan_order $N all 50 2>/dev/null | grep -E 'ORDER|VIEW'
echo "lost: $(LD_LIBRARY_PATH=$LV PANVK_G2_DIAGNOSTICS=1 KBASE_CSF_TEST_LOST=20 timeout 9 $R/bin/vulkan_order $N lost 2>/dev/null | grep -E 'ORDER|LOST' | tr '\n' ';')"
echo "hostimport: $(LD_LIBRARY_PATH=$LV PANVK_G2_HOST_IMPORT=3 timeout 200 $R/bin/vulkan_hostimport $N 16 4 2>/dev/null | grep -E 'DIRTY|UBO|RESULT' | tr '\n' ';')"
echo "vtdep: $(LD_LIBRARY_PATH=$LV timeout 100 $R/bin/vulkan_vtdep $N 6 20000 2>/dev/null | grep RESULT)"
[ "$(faults)" = "$f0" ] || { echo "fault, stop"; exit 5; }
REGRESS_SUITES="msaa tiles depthrb" sh regress.sh $tag > /dev/null 2>&1
p=$(grep -c PASS $D/$tag.txt); x=$(grep -c FAIL $D/$tag.txt); echo "regress pass=$p fail=$x faults=$(faults) $(grep FAIL $D/$tag.txt | cut -d' ' -f1 | tr '\n' ' ')"
