#!/system/bin/sh
# Kirby on the driver and settings that are installed: the pad steps of klong.sh with their times, and SurfaceFlinger's list of frames.
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; cd $R; l=$1; O=sgtotk/$l.lat; S=sgtotk/$l.steps; : > $O; : > $S; rm -f eden/wstop
T="$(date '+%m-%d %H:%M:%S.000')"
sh edenrun.sh $l kirby-forgotten-land.nsp 45 | tail -1; sh edenpad.sh A wait:25 > /dev/null
L=$(dumpsys SurfaceFlinger --list | grep 'SurfaceView\[com.miHoYo.*(BLAST)' | grep -v Background | sed 's/^RequestedLayerState{//; s/ parentId=.*//' | head -1)
(export PADCHK=adj; for r in 1 2; do for s in wait:8 stick:0:-1:3 stick:1:0:3 stick:0:1:3 stick:-1:0:3 rstick:1:0:4 rstick:-1:0:4 stick:0:-1:3 stick:1:0:3 stick:0:1:3 stick:-1:0:3; do echo "$(cut -d' ' -f1 /proc/uptime) $s" >> $S; sh edenpad.sh $s > /dev/null; done; done; echo "$(cut -d' ' -f1 /proc/uptime) end" >> $S; touch eden/wstop) &
while [ ! -e eden/wstop ]; do dumpsys SurfaceFlinger --latency "$L" >> $O; sleep 1.5; done
echo "$(cut -d' ' -f1 /proc/uptime) $(dumpsys SurfaceFlinger --latency "$L" | awk 'NF == 3 && $2 < 9000000000000000000 {t = $2} END {print t}') clock" >> $S
rm -f eden/wstop; logcat -d -T "$T" | grep -E "PANVK_G2_PACE|panvk pace: the screen|panvk pace: frame" | cut -c1-420 > sgtotk/$l.log; grep -v "pace: frame" sgtotk/$l.log | cut -c1-200; tail -3 sgtotk/$l.log
dmesg | grep -icE 'gpu reset|CS FATAL|device lost'; screencap -p sgtotk/$l.png; timeout 20 am force-stop $P; echo WPROBE_DONE
