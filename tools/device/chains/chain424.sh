#!/system/bin/sh
# chain424: exp301 in Eden (Metal Dogs), the third application that loads the driver. Eden's speed limit off, GPU held
# at 979.2 MHz and DDR at 5472 while measuring. Variants in turns, two rounds: d = no property (exp301's default, now
# PANVK_G2_VT_TRACK=226), v = g2.vt.track=2 (what Eden got before exp301), r = g2.record.thread=2 (the TOTKDroid record
# thread, priced in another application); then one diagnostic run with g2.vt.track=483 (226 plus the count and the
# "g2 carry" log). Each run: launch the game, the pad takes it to the first 3D scene, 14 s standing with counters, 12 s
# walking. The live Eden config is copied at the start and written back at the end; the user's driver goes back with
# edenback.sh. Output in sgtotk/c424. usage: sh chain424.sh
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; F=/storage/emulated/0/Android/data/$P/files; CF=$F/config/config.ini
C=$R/sgtotk/c424; G=/sys/class/devfreq/gpufreq_core; DD=/sys/class/devfreq/ddr_devfreq; I=/data/data/$P/files/gpu_driver; cd $R
N=panvk-mali-g2-exp301-719dea0-66c4e739; Z=$R/drv/exp301/$N.zip
stop() { echo "$1"; echo CHAIN424_DONE; exit ${2:-3}; }
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid > /dev/null || pgrep -f 'lorbench|totkab|totkbench|chain42[0-3]' > /dev/null; then stop "busy"; fi
dumpsys window | grep -m1 'mCurrentFocus=' | grep -q $P && stop "Eden is in front, stop"
[ $(sh touched.sh) -ge 60 ] || stop "the screen was touched, stop"
[ -s $Z ] || stop "no $Z" 2; [ -d $R/eden-before ] && stop "an old eden-before is there, move it away first" 2
timeout 20 am force-stop $P
T0=$(cut -d. -f1 /proc/uptime); lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
rm -rf $C; mkdir -p $C $R/eden; cp -p $CF $R/eden/config.keep
echo "user's driver before: $(md5sum $I/libvulkan_panfrost.so | cut -c1-32) $(grep '^driver_path=' $CF | sed 's|.*/||')"
unpin() { pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq; echo 9600000000 > $DD/max_freq; echo 836000000 > $DD/min_freq; }
clearprops() { for p in vt.track record.thread; do setprop debug.mesa.panvk.g2.$p ""; done; }
fin() { unpin; timeout 20 am force-stop $P; clearprops; cat $R/eden/config.keep > $CF; cmp $CF $R/eden/config.keep && echo "config as it was"
  sh edenback.sh | tail -4; [ -d $R/eden-before ] && mv $R/eden-before $R/eden-before-c424
  sh edenpad.sh stop 2> /dev/null; pkill -f 'uinput[.]Uinput'; rm -f $R/eden/*.png $R/eden/config.keep
  echo "user's driver now: $(md5sum $I/libvulkan_panfrost.so | cut -c1-32)"
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo "dmesg $(faults)"; echo CHAIN424_DONE; }
trap fin EXIT; trap 'exit 4' INT TERM HUP
sh edeninst.sh $Z $N | tail -4
sh edenpad.sh start | grep -c GameSir
run() { # label property=value...
  l=$1; shift; [ $(sh touched.sh) -ge 60 ] || exit 4; timeout 20 am force-stop $P; sleep 3
  sed -e "s|^driver_path=.*|driver_path=$F/gpu_drivers/$N.zip|" -e "s|^use_speed_limit=.*|use_speed_limit=false|" \
      -e "s|^use_speed_limit\\\\default=.*|use_speed_limit\\\\default=false|" $R/eden/config.keep > $R/eden/cfg.new; cat $R/eden/cfg.new > $CF; rm $R/eden/cfg.new
  for kv in "$@"; do setprop debug.mesa.panvk.${kv%%=*} ${kv#*=}; done
  echo "#### $l $(date +%T) $* $(grep -E '^use_speed_limit' $CF | tr '\n' ' ')"
  t=$(date '+%m-%d %H:%M:%S.000')
  sh edenrun.sh $l metal-dogs.nsp 35 35 | tail -2
  sh edenpad.sh A wait:4 A wait:4 A wait:25 A wait:2 A wait:2 hold:B:6 A wait:1 A wait:1 A wait:1 A wait:1 A wait:1 A wait:1 A wait:1 A wait:1 wait:4
  sh pinfreq.sh 979200000 50 > /dev/null 2>&1 & sh pinfreq.sh 5472000000 50 0 $DD > /dev/null 2>&1 &
  sleep 5; ( sleep 4; for i in 1 2 3 4 5; do $R/bin/counter_percore > $C/$l-cnt$i.json 2> /dev/null; done ) & cp=$!
  sh edenplay.sh $l-still wait:14 | grep -E 'totalFrames|averageFPS|clock|faults'; wait $cp
  sh edenplay.sh $l-walk stick:1:0:3 stick:0:1:3 stick:-1:0:3 stick:0:-1:3 | grep -E 'totalFrames|averageFPS|clock|faults'
  unpin; clearprops
  echo "driver: $(grep -m1 -o 'Report: Driver: .*' $F/log/eden_log.txt) | $(logcat -d -T "$t" 2>/dev/null | grep -o -E 'panvk g2: [a-z.]*=[0-9]*( \([a-z]*\))?' | sort | uniq -c | tr '\n' ' ')"
  logcat -d -T "$t" 2>/dev/null | grep -E 'g2 carry|vttrack|panvk record' | sed 's/^.*MESA/MESA/' > $C/$l-g2.txt; [ -s $C/$l-g2.txt ] && tail -3 $C/$l-g2.txt
  for f in $R/eden/$l-still-ts.txt $R/eden/$l-still-clk.txt $R/eden/$l-walk-ts.txt; do [ -s $f ] && cp $f $C/; done
  [ "${l#?}" = 1 ] && cp $R/eden/$l-still.png $C/ 2> /dev/null
  [ "$(faults)" = 0 ] || { echo "fault in $l, stop"; exit 5; }; sleep 10; }
for k in 1 2; do run d$k; run v$k g2.vt.track=2; run r$k g2.record.thread=2; done
run g g2.vt.track=483
