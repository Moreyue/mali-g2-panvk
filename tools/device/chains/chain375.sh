#!/system/bin/sh
# chain375: Lookout Landing under the system governor with and without the state-machine shader's 11 draws
# (PANVK_G2_SKIP_FS=121600: what fixing that shader can bring at most), then one round that compiles everything again
# (PAN_G2_LINK_VARY=6 only changes the cache key) and writes the SPIR-V, the binaries and the NIR of every fragment
# shader above 20,000 bytes. usage: sh chain375.sh <tag>
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c375; G=/sys/class/devfreq/gpufreq_core; DD=/sys/class/devfreq/ddr_devfreq
E=/storage/emulated/0/Android/data/com.totkrecompandroid/files; DL=/storage/emulated/0/Download
FP=debug.mesa.panvk.g2.fs.profile; VP=debug.mesa.panvk.g2.vs.profile; DB=debug.mesa.panvk.g2.dump.bin; DS=debug.mesa.panvk.g2.dump.spv
VT=debug.mesa.panvk.g2.vt.track; DG=debug.mesa.panvk.g2.diagnostics; TA=debug.mesa.panvk.g2.trace.after.s
GT=debug.mesa.gpu.traces; GF=debug.mesa.gpu.tracefile; CM=debug.mesa.panvk.utrace.clone.mem.size; UT=/data/user/0/com.totkrecompandroid/files
SK=debug.mesa.panvk.g2.skip.fs; LV=debug.mesa.pan.g2.link.vary; FM=debug.mesa.panvk.g2.dump.fs.min; FC=debug.mesa.panvk.g2.dump.fs.count
EV=$DL/panvk-g2-driver-events.log; ALL="$FP $VP $DB $DS $VT $DG $TA $GT $GF $CM $SK $LV $FM $FC"
cd $R; tag=${1:?tag}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null || pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN375_DONE; exit 3; fi
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
T0=$(cut -d. -f1 /proc/uptime)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() {
  timeout 30 am force-stop com.totkrecompandroid; pkill -f pinfreq.sh
  for p in $ALL; do setprop $p ""; done
  echo $hi > $G/max_freq; echo $lo > $G/min_freq; echo 9600000000 > $DD/max_freq; echo 836000000 > $DD/min_freq
  rm -f $EV $UT/ut-*.csv
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"
  echo "ddr $(cat $DD/min_freq) $(cat $DD/max_freq) gpu $(cat $G/max_freq) $(cat $G/min_freq)"
  echo "dmesg $(faults)"; echo CHAIN375_DONE; }
trap restore EXIT; trap 'exit 4' INT TERM HUP
mkdir -p $C
iv() { # label: trace csv -> 10 s of intervals
  f=$(ls -t $UT/ut-*.csv 2>/dev/null | head -1)
  [ -n "$f" ] || { echo "$1 no trace"; return; }
  echo "$1 trace $(wc -c < $f) bytes"
  awk -F, -v out=$C/$1-iv.txt '
    function flush(   i, q) { q = bq; if (q < 0) q = 9; for (i = 1; i <= n; i++) print q, ev[i] > out; n = 0; bq = -1 }
    { key = $1 "," $2; ns = $3 + 0; if (t0 == 0) t0 = ns
      if (key != last) { flush(); last = key }
      if (ns < t0 + 95e9 || ns > t0 + 100e9) next
      tp = $4
      if (tp ~ /^end_render/ && match($0, /flags=0x[0-9a-f]+/)) { v = substr($0, RSTART + 8, RLENGTH - 8); bq = int(hex(v) / 268435456) % 4 }
      if (tp ~ /^end_barrier/ && match($0, /sync_wait=0x[0-9a-f]+/)) { v = substr($0, RSTART + 12, RLENGTH - 12); bq = int(hex(v) / 16) % 4 }
      if (tp ~ /dispatch/) bq = 2
      ev[++n] = tp " " ns; print > (out ".raw") }
    function hex(s,   i, c, r) { r = 0; s = tolower(s); for (i = 1; i <= length(s); i++) { c = index("0123456789abcdef", substr(s, i, 1)) - 1; r = r * 16 + c } return r }
    END { flush() }' $f
  echo "$1 iv $(wc -l < $C/$1-iv.txt) lines"; rm -f $UT/ut-*.csv; }
w() { # hz label place tag warm [env]
  cp $R/totk-save-out/$3.sav $E/save-out-$3/save_0/slot_00/progress.sav
  GPU_PAGES=1441792 WARM=$5 SAMP=${S:-30} SHOTS=$(($5 + 25)) MOVE= sh $R/totkworld.sh $1 $2 $4 $C LARECOMP_SAVE_DIR=save-out-$3${6:+,$6} 2> /dev/null | grep -E 'fps_mean|clk|WATCHDOG|early'
  grep '\[vk\] t=' $C/$2.log | tail -2 | head -1 | cut -c1-330
  echo "$2 last mode: $(grep -E 'cutscene: presents|cutscene over' $C/$2.log | tail -1) faults $(faults)"
  grep -q totkrecomp $C/$2-focus.txt || { echo "$2: game not in front, stop"; exit 6; }; sleep 10; }
w gov def1 base $tag 100
setprop $SK 121600; w gov skip1 base $tag 100; w gov skip2 base $tag 100; setprop $SK ""
w gov def2 base $tag 100
D="$DL/panvk-spv $DL/panvk-bin $DL/panvk-vsdump"
rm -rf $D; mkdir -p $D; chmod 777 $D
setprop $LV 6; setprop $DB 1; setprop $DS 1; setprop $DG 1; setprop $TA 9999; setprop $FM 20000; setprop $FC 400
w gov dump base $tag 160 LARECOMP_VK_NO_PIPELINE_CACHE=1
for p in $ALL; do setprop $p ""; done
for d in $D; do echo "$d $(ls $d | wc -l)"; done; ls -la $DL/panvk-vsdump | awk '{print $5, $NF}' | sort -rn | head -20
tar -czf $C/dump.tgz -C $DL panvk-spv panvk-bin panvk-vsdump; ls -la $C/dump.tgz; rm -rf $D
