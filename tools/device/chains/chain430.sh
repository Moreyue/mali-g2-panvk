#!/system/bin/sh
# chain430: exp310 (exp309; vkCmdFillBuffer says what it writes; diagnostic tags for compute work that does not)
# through vulkan_vtdep with the new fill cases (a slow dispatch, then vkCmdFillBuffer writes the value into X, read by the
# uniform, storage buffer and address readers), with descriptor sets and with push descriptors: def, 2274, the cut modes,
# skip6 (the negative control: the fill cases have to fail there too); then the 36 regress cases. usage: sh chain430.sh [tag]
R=/data/local/tmp/mali-g2; cd $R; tag=${1:-exp310}; O=/storage/emulated/0/Download/panvk-regress
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN430_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
for push in 0 1; do
  export VTDEP_PUSH=$push; echo "== VTDEP_PUSH=$push"
  sh chain390.sh $tag "def 2274 2274/1 2274/2 skip6" | grep -v CHAIN390_DONE | cut -c1-300
done
unset VTDEP_PUSH
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
sh regress.sh $tag > /dev/null 2>&1; cp $O/$tag.txt $O/$tag-def.txt
echo "regress: $(grep -c PASS $O/$tag-def.txt) pass, $(grep -c FAIL $O/$tag-def.txt) fail, faults $(faults)"; grep FAIL $O/$tag-def.txt | head -5
echo "dmesg $(faults)"; echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo CHAIN430_DONE
