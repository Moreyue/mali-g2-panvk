#!/system/bin/sh
# chain442: TOTK, exp314 against exp320 at its defaults (exp316's recording-thread CPU savings, exp318's copy tracking
# of what vertex shaders read; exp319 and exp320 add diagnostics and the PANVK_G2_IDVS_EARLY switch, off), 监视堡 and
# 卡卡利科村, ABA, record thread 2, system governor, no frame cap, no frame generation.
# usage: sh chain442.sh
R=/data/local/tmp/mali-g2; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN442_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
sh chain386.sh "exp314:2 exp320:2 exp314:2" "base kakariko" 2 - | sed 's/CHAIN386_DONE/totk done/'
echo "dmesg $(faults)"; echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo CHAIN442_DONE
