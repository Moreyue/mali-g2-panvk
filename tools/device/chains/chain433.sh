#!/system/bin/sh
# chain433: exp311 (an event only makes the subqueues of its source scope emit the waits barriers left deferred;
# PANVK_G2_EVENT_LAZY) through vulkan_vtdep with events next to the barrier after each write (VTDEP_EVENT 1-4) and
# without, with descriptor sets and push descriptors. Negative controls: skip6, and g2.event.lazy=2 with VTDEP_EVENT=2
# (the source subqueue keeps its deferred waits too: the read may go ahead of the write; with 4 the runtime's barrier
# still orders it). No skip6 with VTDEP_EVENT=3: the command buffer resets the events there. Then the 36 regress cases.
# usage: sh chain433.sh [tag]
R=/data/local/tmp/mali-g2; cd $R; tag=${1:-exp311}; O=/storage/emulated/0/Download/panvk-regress
LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64; N=$R/drv/$tag/libvulkan_panfrost.so
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN433_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() { for p in $(pidof vulkan_vtdep); do kill -9 $p; done; for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
  echo "dmesg $(faults)"; echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo CHAIN433_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
for push in 0 1; do for ev in 0 1 2 3 4; do
  case $push$ev in 00) V="def 2274 2274/2 skip6";; 03) V="def 2274 2274/1 2274/2";; 0*) V="def 2274 2274/1 2274/2 skip6";;
    10) V="def 2274";; *) V="def 2274 2274/2";; esac
  export VTDEP_PUSH=$push VTDEP_EVENT=$ev; echo "== VTDEP_PUSH=$push VTDEP_EVENT=$ev"
  sh chain390.sh $tag "$V" | grep -v CHAIN390_DONE | cut -c1-400
  [ "$(faults)" = 0 ] || { echo "fault, stop"; exit 5; }
done; done
# event.lazy=0 (the old way: every subqueue emits its deferred waits first) tells a test fault from a driver fault.
export VTDEP_PUSH=0
for l in "0 2" "0 3" "0 4" "2 2" "2 4"; do setprop debug.mesa.panvk.g2.event.lazy ${l% *}; export VTDEP_EVENT=${l#* }
  echo "event.lazy=${l% *} VTDEP_EVENT=${l#* }: $(LD_LIBRARY_PATH=$LV timeout 300 bin/vulkan_vtdep $N 6 20000 0 2> /dev/null | grep -v 'bad=0/' | tr '\n' ' ' | cut -c1-400)"
done
setprop debug.mesa.panvk.g2.event.lazy ""; unset VTDEP_PUSH VTDEP_EVENT
[ "$(faults)" = 0 ] || { echo "fault, stop"; exit 5; }
sh regress.sh $tag > /dev/null 2>&1; cp $O/$tag.txt $O/$tag-def.txt
echo "regress: $(grep -c PASS $O/$tag-def.txt) pass, $(grep -c FAIL $O/$tag-def.txt) fail, faults $(faults)"; grep FAIL $O/$tag-def.txt | head -5
