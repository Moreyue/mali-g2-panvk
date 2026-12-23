#!/system/bin/sh
# Runs a command with lines of Eden's config.ini changed and, with CAP=<kHz>, the clock of cpu4-7 held at or below that: the
# system lowers it to 1968000 after two or three minutes of Kirby, and late frames start there. Everything is put back.
# usage: [CAP=1968000] sh ecfg.sh key=value... -- command...     (not for kb.sh, klong.sh, kdiag2.sh, esoak.sh with cfg.: they
#   change the file themselves; CAP alone is fine)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; CF=/storage/emulated/0/Android/data/$P/files/config/config.ini; KEEP=eden/config.ecfg; cd $R
M=/sys/devices/system/cpu/cpufreq/policy4/scaling_max_freq; keys=; w=; o=$(cat $M)
[ -s $KEEP ] && { echo "$KEEP is there: a run was killed, look first"; exit 2; }
line() { sed -e "s|^$1\\\\default=.*|$1\\\\default=$2|" -e "s|^$1=.*|$1=$3|" $CF > eden/cfg.ec; [ -s eden/cfg.ec ] && cat eden/cfg.ec > $CF; rm -f eden/cfg.ec; }
fin() { [ -n "$w" ] && { kill $w; echo $o > $M; }
  [ -n "$keys" ] && { timeout 20 am force-stop $P; for k in $keys; do line $k "$(grep "^$k.default=" $KEEP | cut -d= -f2)" "$(grep "^$k=" $KEEP | cut -d= -f2)"; done; cmp $KEEP $CF && rm -f $KEEP; }; }
trap fin EXIT; trap 'exit 4' INT TERM HUP
while [ $# -gt 0 ] && [ "$1" != -- ]; do [ -n "$keys" ] || { timeout 20 am force-stop $P; sleep 1; cp $CF $KEEP; }; k=${1%%=*}; keys="$keys $k"; line $k false ${1#*=}; shift; done; shift
[ -n "$CAP" ] && { (while :; do [ $(cat $M) -gt $CAP ] && echo $CAP > $M; sleep 0.2; done) & w=$!; }
"$@"
