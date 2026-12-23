#!/system/bin/sh
# Gates for a build whose default barriers changed: all of vulkan_vtdep (bin/$B, vulkan_vtdep_all if not set) with
# PANVK_G2_PASS_MERGE 0 and 1, descriptor sets and push descriptors, without and with events (VTDEP_EVENT=2), cut 0, 1, 2;
# 8 at once; barrier.skip=6 as the negative control; occlusion queries (oqtest.sh); early varyings forced on (PANVK_G2_IDVS_EARLY=1): vulkan_vtdep
# and the regression; the regression with PASS_MERGE at 1 and 0 (REGRESS="1 0"). About 35 min.
# Then $NEXT, given the same arguments, if nothing was wrong. exp328 and exp329 ran it as seq453.sh with k451.sh next.
# usage: [B=<binary>] [REGRESS="1"] [NEXT=k451.sh] sh gates.sh <tag> [arguments for $NEXT]
R=/data/local/tmp/mali-g2; cd $R; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64; O=/storage/emulated/0/Download/panvk-regress
M=debug.mesa.panvk.g2.pass.merge; S=debug.mesa.panvk.g2.barrier.skip; new=$1; wrong=0
B=${B:-vulkan_vtdep_all}
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then
  echo busy; echo GATES_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence|qi_utils' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
clear() { for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done; }
restore() { for p in $(pidof $B); do kill -9 $p; done; clear; echo "dmesg $(faults)"; echo GATES_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
vt() { LD_LIBRARY_PATH=$LV timeout 500 $R/bin/$B $R/drv/$new/libvulkan_panfrost.so 3 20000 ${1:-0} 2> /dev/null; }
gate() { [ "$(faults)" = 0 ] || { echo "fault after $1, stop"; dmesg | tail -40 > sgtotk/gates-dmesg.txt; exit 5; }; }
sh oqtest.sh $new > sgtotk/oqtest.txt 2>&1; grep -q '^wrong=0' sgtotk/oqtest.txt || wrong=1
echo "queries: $(grep -E '^lazy|^wrong' sgtotk/oqtest.txt | tr '\n' ' ')"; gate queries
# Images that share memory (exp369 or later are right).
o=$(LD_LIBRARY_PATH=$LV timeout 60 $R/bin/vulkan_alias $R/drv/$new/libvulkan_panfrost.so 2> /dev/null | grep RESULT); [ "$o" = "ALIAS_RESULT bad=0" ] || wrong=1; echo "alias: $o"
for v in 0 1; do setprop $M $v
  for ev in 0 2; do for push in 0 1; do for cut in 0 1 2; do
    o=$(VTDEP_PUSH=$push VTDEP_EVENT=$ev vt $cut); r=$(echo "$o" | grep -o 'RESULT bad=.*'); [ "$r" = "RESULT bad=0" ] || wrong=1
    echo "merge=$v event=$ev push=$push cut=$cut: $r $(echo "$o" | grep -v 'bad=0/' | grep -v RESULT | cut -d' ' -f1,2 | tr '\n' ' ' | cut -c1-400)"; gate vtdep
  done; done; done
  for cut in 0 1 2; do
    for i in 1 2 3 4 5 6 7 8; do vt $cut > /data/local/tmp/vm$i.txt & done; wait
    [ $(cat /data/local/tmp/vm?.txt | grep -c 'RESULT bad=0$') = 8 ] || wrong=1
    echo "merge=$v cut=$cut 8 at once: $(cat /data/local/tmp/vm?.txt | grep RESULT | sort | uniq -c | tr '\n' ' ') $(cat /data/local/tmp/vm?.txt | grep -v 'bad=0/' | grep -v RESULT | cut -d' ' -f1 | sort | uniq -c | tr '\n' ' ')"
    rm -f /data/local/tmp/vm?.txt; gate "8 at once"
  done; done
setprop $M 0; setprop $S 6; echo "skip6: $(vt 0 | grep RESULT)"; setprop $S ""
# Another one, exp340 or later: varyings tracked as shaded early, but shaded late. The dvs cases have to be wrong.
setprop debug.mesa.panvk.g2.idvs.early 6; echo "early6: $(vt 0 | grep -E 'RESULT|^dvs' | tr '\n' ' ')"; setprop debug.mesa.panvk.g2.idvs.early ""
# Early varyings for every draw: by default only applications that rewrite their constants in place get them.
E=debug.mesa.panvk.g2.idvs.early; setprop $M 1; setprop $E 1
for ev in 0 2; do for push in 0 1; do for cut in 0 1 2; do
  r=$(VTDEP_PUSH=$push VTDEP_EVENT=$ev vt $cut | grep -o 'RESULT bad=.*'); [ "$r" = "RESULT bad=0" ] || wrong=1
  echo "early=1 event=$ev push=$push cut=$cut: $r"; gate early
done; done; done
if [ -n "${REGRESS-1}" ]; then sh regress.sh $new > /dev/null 2>&1; cp $O/$new.txt $O/$new-early1.txt; [ $(grep -c FAIL $O/$new-early1.txt) = 0 ] || wrong=1
  echo "regress early=1: $(grep -c PASS $O/$new-early1.txt) pass, $(grep -c FAIL $O/$new-early1.txt) fail"; gate "regress early"; fi
setprop $E ""
for v in ${REGRESS-1 0}; do setprop $M $v
  sh regress.sh $new > /dev/null 2>&1; cp $O/$new.txt $O/$new-merge$v.txt; [ $(grep -c FAIL $O/$new-merge$v.txt) = 0 ] || wrong=1
  echo "regress merge=$v: $(grep -c PASS $O/$new-merge$v.txt) pass, $(grep -c FAIL $O/$new-merge$v.txt) fail"; gate "regress $v"
done
clear; echo "wrong=$wrong"
[ $wrong = 0 ] && [ -n "$NEXT" ] && (nohup sh $NEXT "$@" > sgtotk/${NEXT%.sh}.txt 2>&1 < /dev/null &)
exit 0
