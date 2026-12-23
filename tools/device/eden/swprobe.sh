#!/system/bin/sh
# What happens to Kirby's frames when the screen goes from 120 back to 60 Hz, some 3 s after the stick was let go: SurfaceFlinger's own list
# of frames (wanted, shown, ready; ns) around each change. usage: sh swprobe.sh <label> <times> [prop=value]...
# results: sgtotk/<label>-<n>.lat, read with tools/analysis/swprobe.py. Eden's asynchronous GPU emulation and presentation on.
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; cd $R; l=$1; n=$2; shift 2
if [ "$SWP" != 1 ]; then SWP=1 sh ecfg.sh use_asynchronous_gpu_emulation=true async_presentation=true -- sh swprobe.sh $l $n "$@"; exit; fi
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
for kv in "$@"; do setprop debug.mesa.panvk.${kv%%=*} ${kv#*=}; done
sh edenrun.sh $l kirby-forgotten-land.nsp 45 | tail -1; sh edenpad.sh A wait:25 > /dev/null
L=$(dumpsys SurfaceFlinger --list | grep 'SurfaceView\[com.miHoYo.*(BLAST)' | grep -v Background | sed 's/^RequestedLayerState{//; s/ parentId=.*//' | head -1); echo "layer $L"
i=0; while [ $i -lt $n ]; do i=$((i + 1)); f=sgtotk/$l-$i.lat; : > $f
  sh edenpad.sh stick:0:-1:2 stick:1:0:2 stick:0:1:2 stick:-1:0:2 > /dev/null
  k=0; while [ $k -lt 5 ]; do k=$((k + 1)); sleep 1.2; dumpsys SurfaceFlinger --latency "$L" >> $f; done; done
timeout 20 am force-stop $P; for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
logcat -d | grep -o 'panvk pace: the screen.*' | tail -3; echo SWPROBE_DONE
