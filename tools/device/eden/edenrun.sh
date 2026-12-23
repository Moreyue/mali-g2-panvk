#!/system/bin/sh
# usage: sh edenrun.sh <label> <rom file name in SwitchDroid/rom> <seconds> [seconds of screenshots...]
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; F=/storage/emulated/0/Android/data/$P/files; G=/sys/class/devfreq/gpufreq_core
# Without the virtual gamepad no key gets to the game and it stays on its title screen (k499, d498).
[ -p /data/local/tmp/mali-g2/eden/pad.fifo ] && kill -0 $(cat /data/local/tmp/mali-g2/eden/pad.pid) 2> /dev/null || sh /data/local/tmp/mali-g2/edenpad.sh start > /dev/null
l=$1; rom=$2; n=$3; shift 3; C=$R/eden; mkdir -p $C
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid $P > /dev/null || pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "something runs, stop"; exit 3; fi
[ -s /storage/emulated/0/SwitchDroid/rom/$rom ] || { echo "no rom"; exit 2; }
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence|qi_utils' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
input keyevent KEYCODE_WAKEUP; cmd statusbar collapse; t=$(date '+%m-%d %H:%M:%S.000')
am start -a android.intent.action.VIEW -t application/octet-stream -d "content://com.android.externalstorage.documents/tree/primary%3ASwitchDroid%2From/document/primary%3ASwitchDroid%2From%2F$rom" -n $P/org.yuzu.yuzu_emu.activities.EmulationActivity 2>&1 | tail -2
p=0
for s in $*; do
  sleep $((s - p)); p=$s
  screencap -p $C/$l-$s.png
  a=$(pidof $P); [ -n "$a" ] || { echo "at $s s the app is gone"; break; }
  echo "$s s: gpu $(($(cat $G/cur_freq) / 1000000)) MHz, rss $(awk '/VmRSS/ {printf "%d MB", $2/1024}' /proc/$a/status), faults $(faults), focus $(dumpsys window | grep -m1 -o 'mCurrentFocus=.*' | cut -c1-90)"
done
[ $n -gt $p ] && sleep $((n - p))
logcat -d -T "$t" > $C/$l-logcat.txt; cp $F/log/eden_log.txt $C/$l-eden.txt
echo "end: pid $(pidof $P) faults $(faults)"
