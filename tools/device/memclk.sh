#!/system/bin/sh
# Keep the DDR and L3 clocks from dropping while a DroidDeck session (gamescope) runs; the stock limits
# come back when it ends or this script is stopped. Thermal limits are not touched. Run as root.
# usage: sh memclk.sh [ddr_hz] [l3_hz]     (0 leaves that clock alone)
#        sh memclk.sh stop
F=/data/local/tmp/memclk.pid
D=/sys/class/devfreq
[ -f $F ] && { kill "$(cat $F)" 2>/dev/null; sleep 1; }
[ "$1" = stop ] && exit 0
ddr=${1:-9600000000}; l3=${2:-2140800000}
# the stock minimums, written down rather than read: an interrupted run would leave its own values there
restore() { echo 836000000 > $D/ddr_devfreq/min_freq; echo 417792000 > $D/l3_devfreq/min_freq; rm -f $F; }
trap 'restore; exit 0' EXIT INT TERM HUP
echo $$ > $F
while pidof gamescope >/dev/null; do
  # the system resets the limits now and then
  [ "$ddr" != 0 ] && echo $ddr > $D/ddr_devfreq/min_freq
  [ "$l3" != 0 ] && echo $l3 > $D/l3_devfreq/min_freq
  sleep 1
done
