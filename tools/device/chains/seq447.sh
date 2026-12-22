#!/system/bin/sh
# exp326: the read-only cache invalidate of a barrier recorded with a fragment job held back (PANVK_G2_PASS_MERGE) goes
# after that job. Case 55 (mrg-img) of vulkan_vtdep alone on exp325 first: what the wrong steps read. Then exp326 with the
# knob at 0 and 1 (6 frames, 0 bad wanted), 3 (mrg-fs, mrg-vb, mrg-img have to fail) and 1 with skip.pairs=38
# (mrg-ringvb, mrg-ringfs have to fail), 8 at once (three rounds with it on), how many passes went on, what a pass costs,
# then the 36 regress cases with it on and off. Stops at the first fault.
R=/data/local/tmp/mali-g2; cd $R; Q=debug.mesa.panvk.g2.barrier.skip.pairs; new=${1:-exp326}; old=${2:-exp325}
M=debug.mesa.panvk.g2.pass.merge; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64; O=/storage/emulated/0/Download/panvk-regress
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then
  echo busy; echo SEQ447_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() { for p in $(pidof vulkan_vtdep_one); do kill -9 $p; done
  for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
  echo "dmesg $(faults)"; echo SEQ447_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
vt() { LD_LIBRARY_PATH=$LV timeout 500 $R/bin/vulkan_vtdep_one $R/drv/$drv/libvulkan_panfrost.so ${1:-3} 20000 ${2:-0} 2> /dev/null; }
gate() { [ "$(faults)" = 0 ] || { echo "fault after $1, stop"; dmesg | tail -40 > sgtotk/seq447-dmesg.txt; exit 5; }; }
one() { # label push cut frames
  o=$(VTDEP_PUSH=$2 vt $4 $3); echo "$drv $1 push=$2 cut=$3: $(echo "$o" | grep RESULT) | $(echo "$o" | grep -v 'bad=0/' | grep -v RESULT | cut -d' ' -f1,2 | tr '\n' ' ' | tail -c 700)"
  gate "$drv $1 $2 $3"; }
drv=$old; setprop $M 1
for many in 1 2; do echo "== $old mrg-img alone, cut=$many"; VTDEP_ONLY=55 vt 4 $many | head -24; done
drv=$new
for v in 1 0 3 1x; do
  setprop $M ${v%x}; [ $v = 1x ] && setprop $Q 38 || setprop $Q ""
  n=3; case $v in 0|1) n=6;; esac
  for push in 0 1; do for many in 0 1 2; do one merge=$v $push $many $n; done; done
done
setprop $Q ""
for v in 1 1 1 0; do setprop $M $v; for many in 0 1 2; do
  for i in 1 2 3 4 5 6 7 8; do vt 3 $many > /data/local/tmp/vm$i.txt & done; wait
  echo "$drv merge=$v cut=$many 8 at once: $(cat /data/local/tmp/vm?.txt | grep RESULT | sort | uniq -c | tr '\n' ' ') | $(cat /data/local/tmp/vm?.txt | grep -v 'bad=0/' | grep -v RESULT | cut -d' ' -f1 | sort | uniq -c | tr '\n' ' ')"
  rm -f /data/local/tmp/vm?.txt; gate "8 at once"
done; done
setprop $M 1; L=$R/sgtotk/seq447-ev.log
for c in 50 51 52 53 54 55; do
  rm -f $L; touch $L
  setprop debug.mesa.panvk.g2.diagnostics 1; setprop debug.mesa.panvk.g2.trace.file $L; setprop debug.mesa.panvk.g2.trace.after.s 100000
  echo "case $c: $(VTDEP_ONLY=$c vt 60 | grep bad= | head -1) $(grep -h passmerge $L | tail -1 | grep -o 'hold=.*' | cut -c1-300)"; rm -f $L
done; gate diagnostics
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
for v in 0 1; do setprop $M $v; echo "== mprice, merge=$v"; sh mprice.sh $new; gate "mprice $v"; done
for v in 1 0; do setprop $M $v
  sh regress.sh $new > /dev/null 2>&1; cp $O/$new.txt $O/$new-merge$v.txt
  echo "regress merge=$v: $(grep -c PASS $O/$new-merge$v.txt) pass, $(grep -c FAIL $O/$new-merge$v.txt) fail"; grep FAIL $O/$new-merge$v.txt | head -5; gate "regress $v"
done
