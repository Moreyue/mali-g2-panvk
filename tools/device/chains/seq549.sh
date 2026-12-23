#!/system/bin/sh
# Kirby with the clocks of a warm tablet: Eden's vsync at 120 Hz instead of 60 (speed_limit=200 moves only that; the game's clock stays, and Kirby keeps itself
# at 60 by its clock). A frame that misses a tick then waits 8 ms for the next one and not 17, and the driver's pacing can hide it. Against the settings as they are.
# usage: [WAIT=<file in sgtotk>:<marker>] [MIN=3] [SPEED=200] [ORDER="f b f b"] [MORE="cfg.key=value ..."] sh seq549.sh <label>     f: with it, b: 100, as without that file,
# m: with it and MORE, n: 100 and MORE. Results in sgtotk/<label>.txt
# Kirby's own file (edenfinal.sh) goes before the global settings, so the value is changed there and put back at the end.
R=/data/local/tmp/mali-g2; cd $R; L=${1:?label}; n=0; : > sgtotk/$L.txt
I=/storage/emulated/0/Android/data/com.miHoYo.Yuanshen.nightly/files/config/custom/01004D300C5AE000.ini; was=$(sed -n 's/^speed_limit=//p' $I | tr -d '\r')
[ -n "$was" ] || { echo "no speed_limit in Kirby's own file: edenfinal.sh first" | tee sgtotk/$L.txt; exit 2; }
# Eden marks a value that is its default (100) with default=true when it saves, and then goes by that and not by the number (s557 ran at 100 throughout).
speed() { sed -e "s/^speed_limit=.*/speed_limit=$1/" -e 's/^speed_limit.default=.*/speed_limit\\default=false/' $I > eden/own.ini && [ -s eden/own.ini ] && cat eden/own.ini > $I; rm -f eden/own.ini; }
trap 'speed $was' EXIT; trap 'exit 4' INT TERM HUP
[ -n "$WAIT" ] && while ! grep -q ${WAIT#*:} sgtotk/${WAIT%%:*} 2> /dev/null; do sleep 5; done
for o in ${ORDER:-f b f b}; do n=$((n + 1)); s=; case $o in m|n) s=$MORE;; esac; case $o in b|n) v=100;; *) v=${SPEED:-200};; esac
  timeout 20 am force-stop com.miHoYo.Yuanshen.nightly; speed $v; echo "## $o: speed_limit $(sed -n 's/^speed_limit=//p' $I) $s" >> sgtotk/$L.txt
  CAP=1968000 CAP8=2044800 sh ecfg.sh -- sh klong.sh $L-$n$o ${MIN:-3} $s >> sgtotk/$L.txt 2>&1; sleep 20; done
echo SEQ549_DONE >> sgtotk/$L.txt
