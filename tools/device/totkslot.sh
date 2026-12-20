#!/system/bin/sh
# usage: totkslot.sh <zip on the tablet> <file name>: puts the package into TOTKDroid's driver slot (one package there) and starts the app its own way
P=com.totkrecompandroid; E=/storage/emulated/0/Android/data/$P/files; D=$E/drivers; z=$1; n=$2; L=$E/slotcheck.log
pidof $P io.github.freefrank.lostodyssey com.miHoYo.Yuanshen.nightly && { echo "a game runs"; exit 3; }
old=$(ls $D); o=$(stat -c %u:%g $D/$old); T0=$(cut -d. -f1 /proc/uptime)
cat $z > $D/$n; chown $o $D/$n; chmod 660 $D/$n; cmp $z $D/$n || { rm -f $D/$n; echo "copy failed"; exit 2; }
[ "$old" = "$n" ] || case "$old" in panvk-mali-g2-exp2*) rm -f "$D/$old" ;; *) echo "unexpected package left: $old" ;; esac
ls -la $D; getprop | grep -E 'debug.mesa.*\[[^]]'
input keyevent KEYCODE_WAKEUP; rm -rf $E/save-bench $L
am start -n $P/.TOTKRecompAndroidActivity --es env "LARECOMP_NO_LAUNCHER=1,LARECOMP_LOG_FILE=$L,LARECOMP_SAVE_DIR=save-bench,LARECOMP_SAVE_SEED=save,LARECOMP_INPUT=600:A:6,750:A:6,900:A:6,1100:A:6,1300:A:6,1500:A:6" | tail -1
sleep 100; p=$(pidof $P); echo "pid $p"; grep panfrost /proc/$p/maps | awk '{print $6}' | sort -u
md5sum $(grep panfrost /proc/$p/maps | awk '{print $6}' | sort -u | head -1)
screencap -p /data/local/tmp/mali-g2/slot.png
grep -iE 'driver|guest heap' $L | head -8 | cut -c1-200; grep '^\[vk\] t=' $L | tail -20 | awk '{s+=$5; n++; if(!m||$5<m)m=$5} END {print n, "samples, mean", s/n, "min", m, "fps"}'
am force-stop $P; rm -rf $E/save-bench $L; ls -la /data/data/$P/files/drivers | tail -n +4
dmesg | grep -iE 'page fault|gpu reset|soft.reset|CS FATAL|FATAL_CS|device lost' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print "faults", n+0}'
