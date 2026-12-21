#!/system/bin/sh
# Worst case for the G2 补帧 app's GPU clock lock: the lock started from inside the app's cgroup (as su started by the
# app may be), the app sent to the background (Android freezes its cgroup) and then force-stopped (Android kills the
# cgroup). The lock (Settings at 412.8 MHz) has to leave the cgroup, keep running and put the limits back when
# Settings stops. Uses the script the app copied to its own folder (tap 「检查 root」 once). As root.
# usage: sh gpulockcg.sh
F=/data/user/0/io.github.freefrank.g2fg/files/gpulock.sh; D=/sys/class/devfreq/gpufreq_core; S=/data/local/tmp/g2fg-gpulock.state
pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null && { echo busy; exit 3; }
am start -n io.github.freefrank.g2fg/.MainActivity > /dev/null 2>&1; sleep 2
ap=$(pidof io.github.freefrank.g2fg); CG=/sys/fs/cgroup$(grep '^0::' /proc/$ap/cgroup | cut -d: -f3); UG=${CG%/pid_*}
echo "app $ap cgroup $CG"
sh -c "echo \$\$ > $CG/cgroup.procs; exec setsid sh $F start com.android.settings 412800000 42000 > /data/local/tmp/g2fg-gpulock.log 2>&1 < /dev/null" &
sleep 1; . $S; echo "lock pid $pid in $(grep '^0::' /proc/$pid/cgroup)"
am start -a android.settings.SETTINGS > /dev/null; 
for i in 5 10 20 30; do sleep $((i - ${last:-0})); last=$i
  echo "t$i phase=$(cat /data/local/tmp/g2fg-gpulock.phase 2>/dev/null) min=$(cat $D/min_freq) max=$(cat $D/max_freq) frozen=$(grep frozen $CG/cgroup.events 2>/dev/null | cut -d' ' -f2)/$(grep frozen $UG/cgroup.events 2>/dev/null | cut -d' ' -f2) lockstate=$(grep State /proc/$pid/status 2>/dev/null | tr -s '\t ' ' ')"; done
am force-stop io.github.freefrank.g2fg; sleep 2
echo "after app force-stop: lock $(kill -0 $pid 2>/dev/null && echo alive || echo gone) min=$(cat $D/min_freq) max=$(cat $D/max_freq) state $([ -e $S ] && echo left || echo gone)"
am force-stop com.android.settings; sleep 2
echo "after settings stop: min=$(cat $D/min_freq) max=$(cat $D/max_freq) state $([ -e $S ] && echo left || echo gone)"
sh $F check > /dev/null; echo "after check: min=$(cat $D/min_freq) max=$(cat $D/max_freq) state $([ -e $S ] && echo left || echo gone)"
rm -f /data/local/tmp/g2fg-gpulock.log
