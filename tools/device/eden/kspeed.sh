#!/system/bin/sh
# Does Kirby run faster anywhere with Eden's vsync at another rate? From the start through logos, title, loading, play and the pause menu: frames shown a
# second every 4 s, and stills after the same keys, for each speed_limit given. A scene that goes by the vsync shows more frames with a higher one.
# usage: PER=1 sh kspeed.sh <label> <speed>...   writes the speed into Kirby's own settings file, as edenfinal.sh does, and removes that at the end;
#        sh kspeed.sh <label> 0                  once with the settings as they are
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; F=/storage/emulated/0/Android/data/$P/files; C=$F/config/config.ini; O=$F/config/custom/01004D300C5AE000.ini; cd $R; L=$1; shift
[ -e $O ] && [ -n "$PER" ] && { echo "$O is there already"; exit 2; }
one() { s=$1; timeout 20 am force-stop $P; sleep 2; echo "#### $L speed $s ${PER:+own file}"
  [ -z "$PER" ] || { printf '[Core]\nspeed_limit\\use_global=false\nspeed_limit\\default=false\nspeed_limit=%s\n\n[Renderer]\nuse_video_framerate\\use_global=false\nuse_video_framerate\\default=false\nuse_video_framerate=true\n' $s > $O; chown $(stat -c %u:%g $F/config/custom) $O; chmod 660 $O; }
  rm -f eden/stop; dumpsys SurfaceFlinger --timestats -clear -enable > /dev/null
  (k=0; while [ ! -e eden/stop ]; do dumpsys SurfaceFlinger --timestats -clear > /dev/null; a=$(cut -d' ' -f1 /proc/uptime); sleep 4; k=$((k + 4))
    dumpsys SurfaceFlinger --timestats -dump > eden/ks.txt; b=$(cut -d' ' -f1 /proc/uptime)
    awk -v dt=$(echo "$a $b" | awk '{print $2 - $1}') -v k=$k '/layerName/ {y = (/miHoYo|yuzu/ && /SurfaceView|BLAST/)} y && /totalFrames/ {n += $3} END {printf "%d:%.0f ", k, n / dt}' eden/ks.txt; done; echo) &
  sh edenrun.sh $L-$s kirby-forgotten-land.nsp 45 > /dev/null; screencap -p eden/$L-$s-a.png
  p=$(pidof $P); t=$(for d in /proc/$p/task/*; do [ "$(cat $d/comm 2> /dev/null)" = VSyncThread ] && echo ${d##*/}; done | head -1)
  v0=$(grep ^voluntary /proc/$p/task/$t/status | tr -dc 0-9); sleep 5; v1=$(grep ^voluntary /proc/$p/task/$t/status | tr -dc 0-9)
  sh edenpad.sh A wait:25 > /dev/null; screencap -p eden/$L-$s-b.png
  sh edenpad.sh stick:0:-1:3 > /dev/null; sleep 1; screencap -p eden/$L-$s-c.png
  sh edenpad.sh stick:1:0:2 PLUS wait:6 > /dev/null; screencap -p eden/$L-$s-d.png; sh edenpad.sh B wait:4 > /dev/null
  touch eden/stop; sleep 6; echo; echo "vsync $(((v1 - v0) / 5)) a second"; dumpsys SurfaceFlinger --timestats -disable > /dev/null; timeout 20 am force-stop $P; }
trap 'timeout 20 am force-stop $P; touch eden/stop; [ -z "$PER" ] || rm -f $O; echo KSPEED_DONE' EXIT; trap 'exit 4' INT TERM HUP
for s in "$@"; do if [ -n "$PER" ]; then one $s; else one 0; fi; done
