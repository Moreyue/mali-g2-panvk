#!/system/bin/sh
# chain436: TOTK on exp314 (two frames of submissions in flight by default) against the same driver with one frame
# (kbase.inflight.frames=1, the default up to exp313), 监视堡 and 卡卡利科村, two rounds of ABA, record thread 2, system
# governor, no frame cap, no frame generation. usage: sh chain436.sh
R=/data/local/tmp/mali-g2; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN436_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
sh chain386.sh "exp314:2:kbase.inflight.frames=1 exp314:2 exp314:2:kbase.inflight.frames=1" "base kakariko" 2 - | sed 's/CHAIN386_DONE/totk done/'
echo "dmesg $(faults)"; echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo CHAIN436_DONE
