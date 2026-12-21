#!/system/bin/sh
# chain429: exp309 (exp307 counters; exp308: the BC4-BC7 transcoder says what it reads and writes, and after a copy on
# the compute subqueue only waits for that subqueue, with no barrier after it, PANVK_G2_BC_SYNC=1; exp309: push sets
# take part in UBO promotion and textureSize() in FAU words) through vulkan_vtdep with descriptor sets and with push
# descriptors (def, 2274, skip6 as the negative control), the 36 regress cases, and astccheck (BC1 / BC3 / BC7 and the
# ASTC sizes, uploads in one or four parts, image to image copies, mip 2 / layer 2), dmesg after each part.
# usage: sh chain429.sh [tag]
R=/data/local/tmp/mali-g2; cd $R; tag=${1:-exp309}; O=/storage/emulated/0/Download/panvk-regress
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN429_DONE; exit 3; fi
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
for push in 0 1; do
  export VTDEP_PUSH=$push; echo "== VTDEP_PUSH=$push"
  sh chain390.sh $tag "def 2274 skip6" | grep -v CHAIN390_DONE | cut -c1-300
done
unset VTDEP_PUSH
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
sh regress.sh $tag > /dev/null 2>&1; cp $O/$tag.txt $O/$tag-def.txt
echo "regress: $(grep -c PASS $O/$tag-def.txt) pass, $(grep -c FAIL $O/$tag-def.txt) fail, faults $(faults)"; grep FAIL $O/$tag-def.txt | head -5
sh astccheck.sh $tag 2>&1 | grep -E 'FAIL|pass=|skip' | head -12
echo "dmesg $(faults)"; echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"; echo CHAIN429_DONE
