#!/system/bin/sh
# Runs a command with lines of Eden's config.ini changed and, with CAP=<kHz>, the clock of cpu4-7 held at or below that: the
# system lowers it to 1968000 after two or three minutes of Kirby, and late frames start there. Everything is put back.
# CAP8=<kHz> does the same for cpu8-9 (2044800 after some minutes). AFF=<thread>=<hex mask> keeps the threads of that name on
# those CPUs, WATCH=<thread> only looks; both print at the end how often they were seen on each CPU.
# usage: [CAP=1968000] [CAP8=..] [AFF=..] sh ecfg.sh key=value... -- command...     (not for kb.sh, klong.sh, kdiag2.sh, esoak.sh with cfg.: they
#   change the file themselves; CAP alone is fine)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; CF=/storage/emulated/0/Android/data/$P/files/config/config.ini; KEEP=eden/config.ecfg; cd $R
M=/sys/devices/system/cpu/cpufreq/policy4/scaling_max_freq; M8=/sys/devices/system/cpu/cpufreq/policy8/scaling_max_freq; keys=; w=
WATCH=${WATCH:-${AFF%%=*}}
[ -s $KEEP ] && { echo "$KEEP is there: a run was killed, look first"; exit 2; }
line() { sed -e "s|^$1\\\\default=.*|$1\\\\default=$2|" -e "s|^$1=.*|$1=$3|" $CF > eden/cfg.ec; [ -s eden/cfg.ec ] && cat eden/cfg.ec > $CF; rm -f eden/cfg.ec; }
# What is written here is a limit of its own beside the system's, and reading gives the lower of the two: writing back what was read on a
# warm tablet kept cpu4-9 slow after it had cooled down (final555). So the end lets go of ours; the system's stays in force.
free() { cat ${1%/*}/cpuinfo_max_freq > $1; }
fin() { [ -n "$w" ] && { kill $w; [ -n "$CAP" ] && free $M; [ -n "$CAP8" ] && free $M8; }
  [ -n "$WATCH" ] && echo "$WATCH ${AFF#*=} on cpu: $(sort -n eden/where.txt | uniq -c | awk '{n += $1; a[$2] = $1} END {for (i = 0; i < 10; i++) if (a[i]) printf "%d:%d%% ", i, 100 * a[i] / n}')"
  [ -n "$keys" ] && { timeout 20 am force-stop $P; for k in $keys; do line $k "$(grep "^$k.default=" $KEEP | cut -d= -f2)" "$(grep "^$k=" $KEEP | cut -d= -f2)"; done; cmp $KEEP $CF && rm -f $KEEP; }; }
trap fin EXIT; trap 'exit 4' INT TERM HUP
while [ $# -gt 0 ] && [ "$1" != -- ]; do [ -n "$keys" ] || { timeout 20 am force-stop $P; sleep 1; cp $CF $KEEP; }; k=${1%%=*}; keys="$keys $k"; line $k false ${1#*=}; shift; done; shift
hold() { [ -z "$1" ] || [ $(cat $2) -le $1 ] || echo $1 > $2; }
seen() { p=$(pidof $P); [ -n "$p" ] || { t=; return; }
  [ -n "$t" ] && [ -e /proc/$p/task/$t ] || { t=$(for d in /proc/$p/task/*; do [ "$(cat $d/comm 2> /dev/null)" = "$WATCH" ] && echo ${d##*/}; done | head -1); [ -n "$t" ] && [ -n "$AFF" ] && taskset -p ${AFF#*=} $t > /dev/null; }
  [ -n "$t" ] && sed 's/.*) //' /proc/$p/task/$t/stat 2> /dev/null | cut -d' ' -f1,37 | grep '^R' | cut -d' ' -f2 >> eden/where.txt; }
: > eden/where.txt
[ -n "$CAP$CAP8$WATCH" ] && { (t=; while :; do hold "$CAP" $M; hold "$CAP8" $M8; [ -z "$WATCH" ] || seen; sleep 0.2; done) & w=$!; }
"$@"
