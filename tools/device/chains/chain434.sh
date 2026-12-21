#!/system/bin/sh
# chain434: exp314 (exp312: PANVK_G2_VT_TRACK default 2274 for every application; exp314: two frames of submissions in
# flight by default) through vulkan_vtdep with the property unset,
# with descriptor sets and push descriptors, without and with events (VTDEP_EVENT=2), cut modes, skip6 as the negative
# control; then the 36 regress cases. usage: sh chain434.sh [tag]
R=/data/local/tmp/mali-g2; cd $R; tag=${1:-exp314}; O=/storage/emulated/0/Download/panvk-regress
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN434_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() { for p in $(pidof vulkan_vtdep); do kill -9 $p; done; for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
  echo "dmesg $(faults)"; echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo CHAIN434_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
for push in 0 1; do for ev in 0 2; do
  export VTDEP_PUSH=$push VTDEP_EVENT=$ev; echo "== VTDEP_PUSH=$push VTDEP_EVENT=$ev"
  sh chain390.sh $tag "def def/1 def/2 skip6" | grep -v CHAIN390_DONE | cut -c1-400
  [ "$(faults)" = 0 ] || { echo "fault, stop"; exit 5; }
done; done
unset VTDEP_PUSH VTDEP_EVENT
sh regress.sh $tag > /dev/null 2>&1; cp $O/$tag.txt $O/$tag-def.txt
echo "regress: $(grep -c PASS $O/$tag-def.txt) pass, $(grep -c FAIL $O/$tag-def.txt) fail, faults $(faults)"; grep FAIL $O/$tag-def.txt | head -5
