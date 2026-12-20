#!/system/bin/sh
# chain388: synthetic checks of one driver with extra settings, before they go into a game: order and multiview, vertex
# dependences, fsrun hashes against the same driver without the settings, the 44 regression cases.
# usage: sh chain388.sh <tag> <prop suffix>=<value> ...   (pan.g2.latency=23, panvk.g2.record.thread=6)
R=/data/local/tmp/mali-g2; S=$R/sm376; D=/storage/emulated/0/Download/panvk-regress; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64
cd $R; tag=${1:?tag}; shift; N=$R/drv/$tag/libvulkan_panfrost.so; [ -s $N ] || { echo "no driver"; echo CHAIN388_DONE; exit 2; }
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null || pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN388_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
on() { for kv in $SET; do setprop debug.mesa.${kv%%=*} ${kv#*=}; done; }
off() { for kv in $SET; do setprop debug.mesa.${kv%%=*} ""; done; }
SET="$*"
restore() { for p in $(pidof vulkan_fsrun vulkan_vtdep vulkan_order vulkan_tiles vulkan_msaa); do kill -9 $p; done; off
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo "dmesg $(faults)"; echo CHAIN388_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
ok() { [ "$(faults)" = 0 ] || { echo "fault after $1, stop"; exit 5; }; }
fsr() { timeout 300 $R/bin/vulkan_fsrun "$@" 2>&1 | grep -a -E 'FSRUN_RESULT|failed|missing' | tail -1 | grep -o -E 'hash=[0-9a-fx]*|.*failed.*|.*missing.*' | tr '\n' ' '; }
hashes() { for u in 0 1 2; do FSRUN_VS=$S/vary16.spv FSRUN_UBO_b1=$S/cb1_$u.bin FSRUN_UBO_b3=$S/cb3_$u.bin FSRUN_UBO_b4=$S/cb4_$u.bin fsr $N $S/decal2.spv 512 512 2 97 97; done; for t in quad deriv; do fsr $N $S/$t.spv 1920 1080 2; done; }
off; a=$(hashes); on; b=$(hashes); [ "$a" = "$b" ] && echo "fsrun same: $a" || { echo "fsrun DIFFERENT: $a / $b"; exit 6; }; ok fsrun
LD_LIBRARY_PATH=$LV timeout 60 $R/bin/vulkan_order $N all 50 2> /dev/null | grep -E 'VIEW|RESULT'; ok order
LD_LIBRARY_PATH=$LV timeout 100 $R/bin/vulkan_vtdep $N 6 20000 2> /dev/null | grep RESULT; ok vtdep
REGRESS_SUITES="msaa tiles depthrb" sh regress.sh $tag > /dev/null 2>&1
echo "regress pass=$(grep -c PASS $D/$tag.txt) fail=$(grep -c FAIL $D/$tag.txt) $(grep FAIL $D/$tag.txt | cut -d' ' -f1 | tr '\n' ' ')"; ok regress
