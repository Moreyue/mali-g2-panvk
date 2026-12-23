#!/system/bin/sh
# Profile of Kirby for the driver build (driver/android/pgo/README.md) on an installed driver built with PGO=generate, Eden's
# asynchronous GPU emulation on and off: from the start to the stage (load), then walking and turning for about 35 s (run).
# usage: sh kpgo.sh <label>   writes sgtotk/pgo/<label>-{load,run,sync}.profraw
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; F=/storage/emulated/0/Android/data/$P/files; C=$R/sgtotk/pgo; PG=debug.mesa.panvk.g2.pgo; mkdir -p $C; cd $R
[ $(sh touched.sh) -ge 60 ] || { echo touched; echo KPGO_DONE; exit 4; }
l=$1; CF=$F/config/config.ini; KEEP=eden/config.kb; k=use_asynchronous_gpu_emulation
[ -s $KEEP ] && { echo "$KEEP is there: a run was killed, look first"; echo KPGO_DONE; exit 2; }
timeout 20 am force-stop $P; sleep 2; cp $CF $KEEP
line() { sed -e "s|^$k\\\\default=.*|$k\\\\default=$1|" -e "s|^$k=.*|$k=$2|" $CF > eden/cfg.kb; [ -s eden/cfg.kb ] && cat eden/cfg.kb > $CF; rm -f eden/cfg.kb; }
back() { timeout 20 am force-stop $P; line "$(grep "^$k.default=" $KEEP | cut -d= -f2)" "$(grep "^$k=" $KEEP | cut -d= -f2)"; }
fin() { back; cmp $KEEP $CF && rm -f $KEEP; for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done; rm -f $F/p.prof; ls -la $C; echo KPGO_DONE; }
trap fin EXIT; trap 'exit 4' INT TERM HUP
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
W="stick:0:-1:3 stick:1:0:3 stick:0:1:3 stick:-1:0:3 rstick:1:0:4 rstick:-1:0:4 stick:0:-1:3 stick:1:0:3 stick:0:1:3 stick:-1:0:3"
take() { setprop $PG write:$F/p.prof; sleep 4; mv $F/p.prof $C/$l-$1.profraw; }
go() { sh edenrun.sh $l kirby-forgotten-land.nsp 60 | tail -1; sh edenpad.sh A wait:35 > /dev/null; pidof $P > /dev/null || { echo "no game"; exit 5; }; }
line false true; go; take load; setprop $PG reset; sleep 1
sh edenplay.sh $l-still $W | grep -E 'averageFPS|clock|faults'; take run
back; line false false; go; setprop $PG reset; sleep 1; sh edenplay.sh $l-sync $W | grep -E 'averageFPS|clock|faults'; take sync
