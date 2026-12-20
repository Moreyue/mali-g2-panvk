#!/system/bin/sh
# chain384: PANVK_G2_RECORD_THREAD. 5 = commands are copied and executed at the end of the command buffer on the same
# thread (is the copy right, what does it cost), 6 = the driver's thread executes them; both with statistics.
# (1) synthetic tests and regression with each, (2) fsrun hashes against mode 0, (3) Lookout Landing 0 5 6 0 6 and
# Kakariko 0 6, system governor, frame generation off. usage: sh chain384.sh <tag from exp262 on> [1|2|3 ...]
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c384; S=$R/sm376; DL=/storage/emulated/0/Download; D=$DL/panvk-regress
E=/storage/emulated/0/Android/data/com.totkrecompandroid/files; FG=debug.mesa.panvk.g2.framegen; RT=debug.mesa.panvk.g2.record.thread
cd $R; tag=${1:?tag}; PARTS=${2:-1 2 3}; N=$R/drv/$tag/libvulkan_panfrost.so
[ -s $N ] || { echo "no driver"; echo CHAIN384_DONE; exit 2; }
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null || pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN384_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() {
  for p in $(pidof vulkan_fsrun vulkan_vtdep vulkan_order vulkan_tiles vulkan_msaa vulkan_hostimport); do kill -9 $p; done
  timeout 30 am force-stop com.totkrecompandroid; setprop $FG ""; setprop $RT ""
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo "dmesg $(faults)"; echo CHAIN384_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
mkdir -p $C; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64
for part in $PARTS; do case $part in
1) echo "== 1 synthetic"
  for m in 0 5 6; do
    setprop $RT $m; t=$(date '+%m-%d %H:%M:%S.000')
    o=$(LD_LIBRARY_PATH=$LV timeout 60 $R/bin/vulkan_order $N all 50 2>/dev/null | grep -E 'ORDER|VIEW' | tr '\n' ';'); echo "$m order: $o"
    echo "$o" | grep -q 'ORDER_RESULT PASS' || { echo "mode $m does not work, stop"; exit 5; }
    echo "$m lost: $(LD_LIBRARY_PATH=$LV PANVK_G2_DIAGNOSTICS=1 KBASE_CSF_TEST_LOST=20 timeout 9 $R/bin/vulkan_order $N lost 2>/dev/null | grep -E 'ORDER|LOST' | tr '\n' ';')"
    echo "$m hostimport: $(LD_LIBRARY_PATH=$LV PANVK_G2_HOST_IMPORT=3 timeout 200 $R/bin/vulkan_hostimport $N 16 4 2>/dev/null | grep -E 'DIRTY|UBO|RESULT' | tr '\n' ';')"
    echo "$m vtdep: $(LD_LIBRARY_PATH=$LV timeout 100 $R/bin/vulkan_vtdep $N 6 20000 2>/dev/null | grep RESULT)"
    [ $m = 0 ] || { REGRESS_SUITES="msaa tiles depthrb" sh regress.sh $tag > /dev/null 2>&1
    echo "$m regress pass=$(grep -c PASS $D/$tag.txt) fail=$(grep -c FAIL $D/$tag.txt) $(grep FAIL $D/$tag.txt | cut -d' ' -f1 | tr '\n' ' ')"; }
    echo "$m active: $(logcat -d -T "$t" 2>/dev/null | grep -c 'panvk record: command buffers') faults $(faults)"
    [ "$(faults)" = 0 ] || { echo "fault, stop"; exit 5; }
  done ;;
2) echo "== 2 fsrun"
  fsr() { timeout 300 $R/bin/vulkan_fsrun "$@" 2>&1 | grep -a -E 'FSRUN_RESULT|failed|missing' | tail -1 | grep -o -E 'hash=[0-9a-fx]*|zero=[0-9]*|.*failed.*|.*missing.*' | tr '\n' ' '; }
  for m in 0 5 6; do setprop $RT $m
    for t in quad deriv; do echo "$m $t $(unset FSRUN_VS; fsr $N $S/$t.spv 1920 1080 2)"; done
    for u in 0 1 2; do echo "$m decal2 $u $(FSRUN_VS=$S/vary16.spv FSRUN_UBO_b1=$S/cb1_$u.bin FSRUN_UBO_b3=$S/cb3_$u.bin FSRUN_UBO_b4=$S/cb4_$u.bin fsr $N $S/decal2.spv 512 512 2 97 97)"; done
    [ "$(faults)" = 0 ] || { echo "fault, stop"; exit 5; }
  done ;;
3) echo "== 3 TOTK"
  setprop $FG 0; GPU_PAGES=1441792; WARM=110; SAMP=40; MOVE=; export GPU_PAGES WARM SAMP SHOTS MOVE
  w() { # place mode label
    cp $R/totk-save-out/$1.sav $E/save-out-$1/save_0/slot_00/progress.sav
    setprop $RT $2; t=$(date '+%m-%d %H:%M:%S.000'); SHOTS=" "; case $3 in *a) SHOTS=145;; esac
    sh $R/totkworld.sh gov $1-$3 $tag $C LARECOMP_SAVE_DIR=save-out-$1 2> /dev/null | grep -E 'fps_mean|clk|render|threads|WATCHDOG|exited'
    logcat -d -T "$t" 2> /dev/null | grep 'panvk record' | sed 's/^.*panvk record/record/' > $C/$1-$3-rec.txt; head -1 $C/$1-$3-rec.txt; tail -2 $C/$1-$3-rec.txt
    setprop $RT ""; grep -q totkrecomp $C/$1-$3-focus.txt || { echo "$1-$3: game not in front, stop"; exit 6; }
    [ "$(faults)" = 0 ] || { echo "fault in $1-$3, stop"; exit 5; }; sleep 15; }
  w base 0 0a; w base 5 5a; w base 6 6a; w base 0 0b; w base 6 6b; w kakariko 0 0a; w kakariko 6 6a ;;
esac; done
