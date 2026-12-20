#!/system/bin/sh
# Waits until the tablet is unlocked: behind the lock screen an application gets no window, so a benchmark would sit out
# its whole time limit with nothing to measure. Never unlocks anything itself.
# usage: sh unlocked.sh [seconds to wait, default 10800]; exit 0 unlocked, 1 still locked
n=$((${1:-10800} / 10)); said=
locked() { dumpsys window policy | grep -A 2 KeyguardServiceDelegate | grep -q 'showing=true'; }
input keyevent KEYCODE_WAKEUP; sleep 1
while locked; do
  [ -z "$said" ] && { echo "LOCKED $(date +%H:%M:%S), waiting for the user to unlock the tablet"; said=1; }
  [ $n -le 0 ] && { echo "still LOCKED, giving up"; exit 1; }
  n=$((n - 1)); sleep 10
done
[ -n "$said" ] && echo "unlocked $(date +%H:%M:%S)"
exit 0
