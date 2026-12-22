#!/system/bin/sh
# Quick look at the dependencies of a build before it goes into a game: vulkan_vtdep with event modes 0, 2, 5 and 6, merge 1 and 0,
# early varyings on, uncut and cut, the barriers Eden puts around copies (VTDEP_COPYBAR), then 8 at once. Then the controls: unsafe
# settings under which certain cases have to be wrong; one that is not counts as bad. About 8 min.
# usage: [B=<binary>] sh vq.sh <tag> [prop=value...]   (props under debug.mesa.panvk., on for all of it)
R=/data/local/tmp/mali-g2; cd $R; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64; t=$1; shift; B=${B:-vulkan_vtdep_all}; P=debug.mesa.panvk; bad=0
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo busy; echo VQ_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
trap 'for p in $(getprop | grep -o "debug\.mesa\.[a-z0-9.]*" | sort -u); do setprop $p ""; done; echo "bad=$bad dmesg $(faults)"; echo VQ_DONE' EXIT; trap 'exit 4' INT TERM HUP
for kv in "$@"; do setprop $P.${kv%%=*} ${kv#*=}; done
vt() { LD_LIBRARY_PATH=$LV timeout 300 $R/bin/$B $R/drv/$t/libvulkan_panfrost.so 3 20000 ${1:-0} 2>&1; }
one() { o=$(vt $1); case "$o" in *"RESULT bad=0"*) ;; *) bad=$((bad + 1));; esac
  echo "$2 cut=$1: $(echo "$o" | grep -v 'bad=0/' | tr '\n' ' ' | cut -c1-500)"; [ "$(faults)" = 0 ] || { echo fault; exit 5; }; }
for m in 1 0; do setprop $P.g2.pass.merge $m
  for ev in 0 2 5 6; do for cut in 0 1 2; do export VTDEP_EVENT=$ev; one $cut "merge=$m event=$ev"; done; done
  export VTDEP_EVENT=0; VTDEP_PUSH=1; export VTDEP_PUSH; one 0 "merge=$m push"; one 2 "merge=$m push"; unset VTDEP_PUSH
done
setprop $P.g2.pass.merge ""; export VTDEP_COPYBAR=1; for cut in 0 1 2; do one $cut "copybar"; done; VTDEP_PUSH=1; export VTDEP_PUSH; one 0 "copybar push"; unset VTDEP_PUSH
setprop $P.g2.idvs.early 1; one 0 "copybar early"; one 2 "copybar early"; unset VTDEP_COPYBAR
for ev in 0 5; do for cut in 0 1 2; do export VTDEP_EVENT=$ev; one $cut "early event=$ev"; done; done
setprop $P.g2.idvs.early ""; export VTDEP_EVENT=0
for cut in 0 2; do for i in 1 2 3 4 5 6 7 8; do vt $cut > /data/local/tmp/vm$i.txt & done; wait
  n=$(cat /data/local/tmp/vm?.txt | grep -c 'RESULT bad=0$'); [ $n = 8 ] || bad=$((bad + 1)); echo "8 at once cut=$cut: $n good $(cat /data/local/tmp/vm?.txt | grep -v 'bad=0/' | grep -v RESULT | cut -d' ' -f1 | sort | uniq -c | tr '\n' ' ')"; rm -f /data/local/tmp/vm?.txt; done
# Controls: with an unsafe setting these cases have to be wrong, or the check above has shown nothing.
neg() { l=$1; shift; o=$(vt 0); for c in "$@"; do echo "$o" | grep -q "^$c bad=[1-9]" || { bad=$((bad + 1)); echo "control $l: $c was not wrong"; }; done
  echo "control $l: $(echo "$o" | grep -v 'bad=0/' | cut -d' ' -f1,2 | tr '\n' ' ' | cut -c1-600)"; [ "$(faults)" = 0 ] || { echo fault; exit 5; }; }
va=$(getprop $P.g2.vt.async); A=$P.g2.vt.async; K=$P.g2.barrier.skip.pairs
setprop $K 128; neg skip128 mrg-full; setprop $K ""
# Vertex work going on at a barrier for everything, and nothing left that makes it wait.
li=$(getprop $P.g2.inv.lazy); setprop $K 6; setprop $A 15; setprop $P.g2.inv.lazy 3; neg async15,skip6 mrg-vswar
setprop $K ""; setprop $A "$va"; setprop $P.g2.inv.lazy "$li"
export VTDEP_COPYBAR=1
setprop $A 7; neg async7 mrg-vswar; setprop $K 64; neg async7,skip64 mrg-vswr; setprop $A "$va"
neg skip64 mrg-vscopy mrg-vsrc mrg-cpvb mrg-cpvsubo mrg-cpvsssbo mrg-cpbda
# With early varyings only: late ones are listed with the fragment work, which is waited for.
setprop $P.g2.idvs.early 1; setprop $K 128; neg early,skip128 mrg-vfcp mrg-vcol
setprop $K 2; setprop $A 7; neg early,async7,skip2 mrg-vfwar mrg-cfv; setprop $K ""; setprop $A "$va"
# Nothing invalidated; then varyings shaded late, but tracked as if they were not.
setprop $P.g2.barrier.skip 8; neg early,skip8 mrg-vinv mrg-cinv; setprop $P.g2.barrier.skip ""
setprop $P.g2.idvs.early 5; neg early5 mrg-vslate; setprop $P.g2.idvs.early ""
setprop $K 64; neg late,skip64 mrg-fvcp
