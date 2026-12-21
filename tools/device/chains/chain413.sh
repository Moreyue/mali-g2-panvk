#!/system/bin/sh
# chain413: exp294 (a descriptor pool finds a layout it knows in up to 8 of 1024 slots instead of 1 of 256; a command
# queue takes one reference per pipeline layout, set layout and update template, not one per command). Regression with
# the record thread on (debug.mesa.panvk.g2.record.thread=2, so that the test's commands go through the queue), then
# TOTK at 监视堡 and 卡卡利科村, exp293 and exp294 in turns, with the regression of exp294 at default settings first,
# system governor, no frame cap, no frame generation. usage: sh chain413.sh
R=/data/local/tmp/mali-g2; D=/storage/emulated/0/Download/panvk-regress; RT=debug.mesa.panvk.g2.record.thread; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN413_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
setprop $RT 2
REGRESS_SUITES="msaa tiles depthrb" sh regress.sh exp294 > /dev/null 2>&1
setprop $RT ""
echo "exp294 record thread 2: regress pass=$(grep -c PASS $D/exp294.txt) fail=$(grep -c FAIL $D/exp294.txt) faults $(faults)"
cp $D/exp294.txt $D/exp294-rt2.txt
[ "$(faults)" = 0 ] || { echo CHAIN413_DONE; exit 5; }
sh chain386.sh "exp293:2 exp294:2" "base kakariko" 2 exp294 | sed 's/CHAIN386_DONE/totk done/'
echo CHAIN413_DONE
