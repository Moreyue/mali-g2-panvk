#!/system/bin/sh
# The app's GPU clock lock (gpulock.sh) with a fake board temperature, to see what the hot branch writes while a game
# runs and what the system writes back. First the game alone for the system's own limits, then the lock: held, hot,
# cool again, Home (away), back in front, game stopped. As root; refuses while a game or a lock is running.
# usage: sh gpulocktest.sh <gpulock.sh> <package> <hz>
G=${1:?gpulock.sh}; P=${2:?package}; HZ=${3:?hz}; D=/sys/class/devfreq/gpufreq_core
F=/data/local/tmp/gl-fake-temp; X=/data/local/tmp/gl-test.sh; PH=/data/local/tmp/g2fg-gpulock.phase
pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null && { echo "a game is running, stop"; exit 3; }
[ -s /data/local/tmp/g2fg-gpulock.state ] && { echo "a lock is on, stop"; exit 9; }
sed "s|T=/sys/class/thermal/thermal_message/board_sensor_temp|T=$F|" $G > $X
grep -q "T=$F" $X || { echo "could not point the copy at the fake temperature"; exit 2; }
show() { echo "$1 $(cat $PH 2> /dev/null | tr ' ' _) min=$(($(cat $D/min_freq) / 100000)) max=$(($(cat $D/max_freq) / 100000)) cur=$(($(cat $D/cur_freq) / 100000))"; }
start_game() { monkey -p $P -c android.intent.category.LAUNCHER 1 > /dev/null 2>&1; }
show before
start_game; for i in $(seq 1 12); do sleep 1; show "alone$i"; done
am force-stop $P; sleep 3; show "stopped"
echo 30000 > $F; sh $X start $P $HZ 42000 > /dev/null 2>&1 &
start_game; for i in $(seq 1 12); do sleep 1; show "held$i"; done
echo 50000 > $F; for i in $(seq 1 10); do sleep 1; show "hot$i"; done
echo 40000 > $F; for i in 1 2 3; do sleep 1; show "cooling$i"; done
echo 30000 > $F; for i in 1 2 3; do sleep 1; show "cool$i"; done
input keyevent KEYCODE_HOME; for i in 1 2 3 4 5; do sleep 1; show "home$i"; done
start_game; for i in 1 2 3; do sleep 1; show "back$i"; done
am force-stop $P; for i in 1 2 3 4; do sleep 1; show "exit$i"; done
echo "state file $([ -e /data/local/tmp/g2fg-gpulock.state ] && echo left || echo gone)"
rm -f $X $F
