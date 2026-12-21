#!/system/bin/sh
# chain390: vulkan_vtdep with several PANVK_G2_VT_TRACK values, alone and under the load of 8 processes. 34 has to be
# right, 18 has to fail in frag-tex (else the test cannot tell). usage: sh chain390.sh <tag> ["<values>"]
# A value may carry the cut mode (34/2): 1 cuts between every write and read, 2 submits each piece on its own too.
# skip6 stands for g2.barrier.skip.pairs=6, the negative control: every case that can tell has to fail there.
# def leaves the property unset (the driver's own default).
R=/data/local/tmp/mali-g2; LV=/vendor/lib64:/vendor/lib64/egl:/system/lib64; P=debug.mesa.panvk.g2.vt.track; Q=debug.mesa.panvk.g2.barrier.skip.pairs
cd $R; tag=${1:?tag}; V=${2:-2 34 18}; N=$R/drv/$tag/libvulkan_panfrost.so; [ -s $N ] || { echo "no driver"; echo CHAIN390_DONE; exit 2; }
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null || pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN390_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() { for p in $(pidof vulkan_vtdep); do kill -9 $p; done; setprop $P ""; setprop $Q ""; echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo "dmesg $(faults)"; echo CHAIN390_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
vt() { LD_LIBRARY_PATH=$LV timeout 300 $R/bin/vulkan_vtdep $N ${1:-6} 20000 $many 2> /dev/null; }
for v in $V; do many=0; case $v in */*) many=${v#*/};; esac; w=${v%/*}
  if [ $w = skip6 ]; then setprop $P 2; setprop $Q 6; elif [ $w = def ]; then setprop $P ""; setprop $Q ""; else setprop $P $w; setprop $Q ""; fi
  o=$(vt); echo "$v alone: $(echo "$o" | grep -E 'RESULT') | $(echo "$o" | grep -v 'bad=0/' | grep -v RESULT | tr '\n' ' ')"
  for i in 1 2 3 4 5 6 7 8; do vt 3 > /data/local/tmp/vt$i.txt & done; wait
  echo "$v 8 at once: $(cat /data/local/tmp/vt?.txt | grep RESULT | sort | uniq -c | tr '\n' ' ') | $(cat /data/local/tmp/vt?.txt | grep -v 'bad=0/' | grep -v RESULT | cut -d' ' -f1 | sort | uniq -c | tr '\n' ' ')"
  rm -f /data/local/tmp/vt?.txt; [ "$(faults)" = 0 ] || { echo "fault with $v, stop"; exit 5; }; done
