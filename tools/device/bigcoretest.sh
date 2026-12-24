#!/system/bin/sh
# Does bigcore.sh (the app's placing of one thread on the largest cores) give everything back? A game (Eden) has to be running in
# front. In turns: stop, the script killed (kill -9) and check, Home and back, the game stopped. After each the threads of the
# game on the largest cores only and those with a clamp are counted: they must be as many as before. A thread is moved only when
# frames come late, so run it with the clocks held down; the stick is moved all the time.
# STEPS="home" runs only that (default "stop kill home"). TAP="1704 1136": tapped after coming back (Eden stays paused until its
# play button in the middle of the screen is pressed).
# usage: CAP=1804800 CAP8=1497600 sh ecfg.sh -- sh bigcoretest.sh <package> <activity of the game> [stop: also stop the game]
R=/data/local/tmp/mali-g2; cd $R; P=${1:?package}; A=${2:?activity}; S=/data/local/tmp/g2fg-bigcore.state
trap 'touch eden/bigstop; sh bigcore.sh stop > /dev/null; sleep 1; rm -f eden/bigstop; echo BIGTEST_DONE' EXIT; trap 'exit 4' INT TERM HUP
rm -f eden/bigstop; (while [ ! -e eden/bigstop ]; do sh edenpad.sh stick:0:-1:3 stick:1:0:3 stick:0:1:3 stick:-1:0:3 > /dev/null 2>&1 || sleep 1; done) &
now() { p=$(pidof $P); [ -n "$p" ] || { echo "game gone"; return; }; echo "on the largest cores $(grep -l '^Cpus_allowed:.*[	 0,]300$' /proc/$p/task/*/status 2> /dev/null | wc -l), clamped $(grep -l '^uclamp.min  *: *[1-9]' /proc/$p/task/*/sched 2> /dev/null | wc -l), state file $([ -e $S ] && echo there || echo none), scripts $(ps -A -o ARGS | grep -c '^sh bigcore.sh start')"; }
start() { (setsid sh bigcore.sh start $P > eden/big.log 2>&1 < /dev/null &); }
held() { n=0; while [ $n -lt 40 ]; do sh bigcore.sh status | grep -q holding && return 0; sleep 1; n=$((n + 1)); done; echo "not moved within 40 s: $(sh bigcore.sh status)"; return 1; }
echo "before: $(now)"; for step in ${STEPS:-stop kill home}; do case $step in
stop) start; held; echo "moved: $(now) $(sh bigcore.sh status)"; sh bigcore.sh stop; echo "after stop: $(now)" ;;
kill) start; held; . $S; kill -9 $pid; sleep 1; echo "killed: $(now)"; sh bigcore.sh check; echo "after check: $(now)" ;;
home) start; held; input keyevent HOME; sleep 9; echo "home: $(now) $(sh bigcore.sh status)"
am start --activity-reorder-to-front --activity-single-top -n $P/$A > /dev/null 2>&1; sleep 3; [ -z "$TAP" ] || input tap $TAP; sleep 3; echo "back: $(now) $(sh bigcore.sh status) $(cat /proc/$(pidof $P)/cgroup | grep cpuset)"; held; echo "moved again: $(now) $(sh bigcore.sh status)" ;;
esac; done
[ -z "$3" ] || { am force-stop $P; sleep 8; echo "game stopped: $(now) $(sh bigcore.sh status) scripts $(ps -A -o ARGS | grep -c '^sh bigcore.sh start') state $([ -e $S ] && echo there || echo none)"; }
