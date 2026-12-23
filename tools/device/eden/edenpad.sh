#!/system/bin/sh
# A virtual gamepad with the ids Eden's controls are bound to. usage: edenpad.sh start | stop | <step>...
# Eden has to be in front before each step. PADCHK=adj asks the system only before the first and then looks at the process's rank, which costs
# the game nothing.
# steps: A B X Y PLUS L R ZR (a press of 0.12 s), UP DOWN LEFT RIGHT (d-pad), stick:<x>:<y>:<s> (-1..1), rstick:..., hold:<btn>:<s>, wait:<s>,
# fly:<x>:<y>:<s> (stick with B pressed again and again: Kirby jumps and floats over what is in the way)
R=/data/local/tmp/mali-g2; Q=$R/eden/pad.fifo; P=com.miHoYo.Yuanshen.nightly
ab() { echo "{\"code\":$1,\"info\":{\"value\":0,\"minimum\":$2,\"maximum\":$3,\"fuzz\":0,\"flat\":0,\"resolution\":0}}"; }
ev() { echo "{\"id\":1,\"command\":\"inject\",\"events\":[$1,0,0,0]}" > $Q; }
if [ "$1" = start ]; then
  mkdir -p $R/eden; rm -f $Q; mkfifo $Q
  (setsid uinput - < $Q > $R/eden/pad.log 2>&1 &)
  (setsid sh -c "exec 9> $Q; echo \$\$ > $R/eden/pad.pid; while :; do sleep 1000; done" > /dev/null 2>&1 &)
  sleep 1
  echo "{\"id\":1,\"command\":\"register\",\"name\":\"GameSir-Nova 2 Lite 1\",\"vid\":13623,\"pid\":4110,\"bus\":\"usb\",\"configuration\":[{\"type\":100,\"data\":[1,3]},{\"type\":101,\"data\":[304,305,307,308,310,311,314,315,317,318]},{\"type\":103,\"data\":[0,1,2,5,9,10,16,17]}],\"abs_info\":[$(ab 0 -32768 32767),$(ab 1 -32768 32767),$(ab 2 -32768 32767),$(ab 5 -32768 32767),$(ab 9 0 255),$(ab 10 0 255),$(ab 16 -1 1),$(ab 17 -1 1)]}" > $Q
  sleep 2; cat $R/eden/pad.log; dumpsys input | grep -m2 -A2 "GameSir"; exit; fi
if [ "$1" = stop ]; then pkill -f "eden/pad[.]fifo"; pkill -f "uinput[.]Uinput"; rm -f $Q $R/eden/pad.pid; exit; fi
v() { awk -v v=$1 'BEGIN {printf "%d", v * 32000}'; }
b() { case $1 in A) c=305 ;; B) c=304 ;; X) c=308 ;; Y) c=307 ;; PLUS) c=315 ;; MINUS) c=314 ;; L) c=310 ;; R) c=311 ;; *) c=; esac
  case $1 in ZL) ev "3,10,$(($2 * 255))" ;; ZR) ev "3,9,$(($2 * 255))" ;; *) ev "1,$c,$2" ;; esac; }
n=0; for s in $*; do n=$((n + 1))
  if [ "$PADCHK" = adj ] && [ $n -gt 1 ]; then [ "$(cat /proc/$(pidof $P)/oom_score_adj 2> /dev/null)" = 0 ]; else dumpsys window | grep 'mCurrentFocus=' 2>/dev/null | head -1 | grep -q $P; fi || { echo "Eden is not in front, stop"; exit 3; }
  set -- $(echo $s | tr ':' ' ')
  case $1 in
    wait) sleep $2 ;;
    hold) b $2 1; sleep $3; b $2 0 ;;
    stick) ev "3,0,$(v $2),3,1,$(v $3)"; sleep $4; ev '3,0,0,3,1,0' ;;
    fly) ev "3,0,$(v $2),3,1,$(v $3)"; m=$(($4 * 5 / 2)); while [ $m -gt 0 ]; do m=$((m - 1)); b B 1; sleep 0.12; b B 0; sleep 0.26; done; ev '3,0,0,3,1,0' ;;
    rstick) ev "3,2,$(v $2),3,5,$(v $3)"; sleep $4; ev '3,2,0,3,5,0' ;;
    UP) ev '3,17,-1'; sleep 0.12; ev '3,17,0' ;;
    DOWN) ev '3,17,1'; sleep 0.12; ev '3,17,0' ;;
    LEFT) ev '3,16,-1'; sleep 0.12; ev '3,16,0' ;;
    RIGHT) ev '3,16,1'; sleep 0.12; ev '3,16,0' ;;
    *) b $1 1; sleep 0.12; b $1 0 ;;
  esac
  sleep 0.3
done
