#!/system/bin/sh
# chain374: the 50 ms pass of chain373 (Lookout Landing, two colour targets, 11 draws) draw by draw, and the draw list
# and GLSL of its first shader. usage: sh chain374.sh <tag>
R=/data/local/tmp/mali-g2; C=$R/sgtotk/c374; G=/sys/class/devfreq/gpufreq_core; DD=/sys/class/devfreq/ddr_devfreq
E=/storage/emulated/0/Android/data/com.totkrecompandroid/files; DL=/storage/emulated/0/Download
FP=debug.mesa.panvk.g2.fs.profile; VP=debug.mesa.panvk.g2.vs.profile; DB=debug.mesa.panvk.g2.dump.bin; DS=debug.mesa.panvk.g2.dump.spv
VT=debug.mesa.panvk.g2.vt.track; DG=debug.mesa.panvk.g2.diagnostics; TA=debug.mesa.panvk.g2.trace.after.s
GT=debug.mesa.gpu.traces; GF=debug.mesa.gpu.tracefile; CM=debug.mesa.panvk.utrace.clone.mem.size; UT=/data/user/0/com.totkrecompandroid/files
EV=$DL/panvk-g2-driver-events.log; ALL="$FP $VP $DB $DS $VT $DG $TA $GT $GF $CM"
cd $R; tag=${1:?tag}
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null || pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "busy, stop"; echo CHAIN374_DONE; exit 3; fi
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
  echo "dmesg $(faults)"; echo CHAIN374_DONE; }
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
DDR=9600000000; export DDR
D6=$E/dbg374; own=$(stat -c %u:%g $E/totkrecompandroid.ini); rm -rf $D6; mkdir $D6; chown $own $D6; chmod 2770 $D6
w 238740000 gd-n base $tag 150 LARECOMP_GPUPROF_AT=2300:2310,LARECOMP_GPUPROF_DRAWS=1
w gov dl base $tag 85 LARECOMP_DEBUG_FRAME=2300,LARECOMP_LOG_DRAWS=1,LARECOMP_DEBUG_TEXSTATE=1,LARECOMP_DEBUG_DIR=$D6,LARECOMP_SAVE_MSL=1,LARECOMP_DUMP_FS=${FSH:-65e594e0de0b86a8},LARECOMP_DEBUG_NO_PASSES=1
mkdir -p $C/dl; cp -r $D6/* $C/dl/; ls $C/dl | wc -l; grep -c '\[draw\]' $C/dl.log; rm -rf $D6
