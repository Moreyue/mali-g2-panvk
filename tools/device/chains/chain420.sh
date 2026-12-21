#!/system/bin/sh
# chain420: exp300 (PANVK_G2_TILED_BLOCKS, default 1: compressed 2D images with any block size, ASTC 5x5 to 12x12
# included, are U-interleaved instead of LINEAR). astccheck.sh with the new vulkan_tiles (block size from the format)
# on exp295 (ASTC other than 4x4 still LINEAR), exp300, exp300 with PANVK_G2_TILED_BLOCKS=0; then the synthetic
# regression on exp300. usage: sh chain420.sh
R=/data/local/tmp/mali-g2; D=/storage/emulated/0/Download/panvk-regress; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN420_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
sh astccheck.sh exp295 vulkan_tiles_new
sh astccheck.sh exp300 vulkan_tiles_new
A=PANVK_G2_TILED_BLOCKS=0 sh astccheck.sh exp300 vulkan_tiles_new
echo "faults $(faults)"
REGRESS_SUITES="msaa tiles depthrb" sh regress.sh exp300 > /dev/null 2>&1
echo "exp300 regress pass=$(grep -c PASS $D/exp300.txt) fail=$(grep -c FAIL $D/exp300.txt) faults $(faults)"
grep FAIL $D/exp300.txt | head -5
echo CHAIN420_DONE
