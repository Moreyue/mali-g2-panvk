#!/system/bin/sh
# usage: edenplay.sh <label> <steps...>: frame rate, GPU clock and faults of Eden while the pad steps run (stops when the screen was touched)
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; l=$1; shift; cd $R
t=$(sh touched.sh); [ $t -lt 60 ] && { echo "touched ${t}s ago, stop"; exit 4; }
G=$(ls -d /sys/class/devfreq/*mali* /sys/class/devfreq/*gpu* 2>/dev/null | head -1)
dumpsys SurfaceFlinger --timestats -clear -enable > /dev/null; s=$(date +%s%N | cut -c1-13); d0=$(dmesg | grep -ciE 'mali.*(fault|hang|reset)')
(while [ ! -e eden/stop ]; do echo "$(cat $G/cur_freq) $(cat /sys/class/kgsl/kgsl-3d0/gpubusy 2>/dev/null)"; sleep 0.5; done > eden/$l-clk.txt) &
sh edenpad.sh $*; r=$?
touch eden/stop; e=$(date +%s%N | cut -c1-13); dumpsys SurfaceFlinger --timestats -dump > eden/$l-ts.txt; dumpsys SurfaceFlinger --timestats -disable > /dev/null; sleep 1; rm -f eden/stop
echo "== $l rc $r, $((e - s)) ms, touched $(sh touched.sh)s ago"
awk '/layerName/ {n = $0; y = (n ~ /miHoYo|yuzu/ && n ~ /SurfaceView|BLAST/)} y && /(layerName|totalFrames|droppedFrames |averageFPS)/ {print}  y && /present2present histogram/ {getline; print substr($0, 1, 700); y = 0}' eden/$l-ts.txt
awk '{s += $1; n++; if ($1 > m) m = $1} END {if (n) printf "gpu clock avg %.0f MHz max %.0f MHz (%d samples)\n", s / n / 1e6, m / 1e6, n}' eden/$l-clk.txt
echo "faults $(($(dmesg | grep -ciE 'mali.*(fault|hang|reset)') - d0)), rss $(awk '/VmRSS/ {printf "%.1f GB", $2 / 1048576}' /proc/$(pidof $P)/status), soc $(dumpsys thermalservice | grep -m1 -o 'mValue=[0-9.]*')"
screencap -p eden/$l.png
