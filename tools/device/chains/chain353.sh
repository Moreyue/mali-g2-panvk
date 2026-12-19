#!/system/bin/sh
# chain353 (exp250 vs vendor): the world while the right stick turns the camera round and round (the user's hint; most
# runs so far stood still). Governor, the app's settings, a scratch save. m ours, v vendor, in turn; f ours with frame
# generation and a recording; x ours and y vendor with the app's frame rate limit off. The scripted input counts game
# frames and the vendor makes few of them, so the stick is simply held from frame 1400 on (the world is there from about
# frame 1290) and only samples past frame 1450 and 85 s count. usage: sh chain353.sh exp250
VS=debug.mesa.panvk.g2.idvs.stage; FF=debug.mesa.panvk.g2.finish.noflush; SP=debug.mesa.panvk.g2.barrier.skip.pairs; NG=debug.mesa.panvk.g2.skip.noglobal; PT=debug.mesa.panvk.g2.sbw.partial; PR=debug.mesa.panvk.g2.promo.reuse
R=/data/local/tmp/mali-g2; W=$R/sgtotk; T=/storage/emulated/0/Download/panvk-totk; C=$W/c353
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core; DL=/storage/emulated/0/Download
D=/storage/emulated/0/Download/panvk-regress
P=io.github.freefrank.lostodyssey
DDRSTEP=9600000000
cd $R; tag=${1:?tag}; BS=$tag
PI=debug.mesa.panvk.g2.promo.imm; KB=debug.mesa.pan.g2.kbits; ZP=debug.mesa.panvk.g2.zs.preload; ZH=debug.mesa.panvk.g2.zs.pre.hsr; DS=debug.mesa.panvk.g2.dump.spv; UI=debug.mesa.pan.g2.uniform.if; HS=debug.mesa.panvk.g2.hsr; HP=debug.mesa.panvk.g2.hsr.pass; HD=debug.mesa.panvk.g2.hsr.discard; EC=debug.mesa.panvk.g2.empty.clear; AC=debug.mesa.panvk.g2.anb.crc; IG=debug.mesa.panvk.g2.import.group; VN=debug.mesa.panvk.g2.vary.nofs; UN=debug.mesa.pan.g2.unroll; AR=debug.mesa.pan.g2.afbc.r32; AY=debug.mesa.pan.g2.afbc.ytr; LV=debug.mesa.pan.g2.link.vary; FC=debug.mesa.panvk.g2.afbc.crc; CI=debug.mesa.panvk.g2.crc.intersect; CB=debug.mesa.panvk.g2.crc.bpp; DG=debug.mesa.panvk.g2.diagnostics; UA=debug.mesa.panvk.g2.unused.att; TA=debug.mesa.panvk.g2.trace.after.s; TF=debug.mesa.pan.g2.tex.size.fau; DS=debug.mesa.panvk.g2.dump.spv; UI=debug.mesa.pan.g2.uniform.if; IS=debug.mesa.pan.g2.isel; EI=debug.mesa.pan.g2.empty.if; HM=debug.mesa.panvk.g2.hier.mask; FS=debug.mesa.pan.g2.fau.slots; CA=debug.mesa.pan.g2.cbuf.addr; FU=debug.mesa.pan.g2.fuse.csel; PD=debug.mesa.panvk.g2.bda.widen.never; KB2=debug.mesa.pan.g2.kbits; HB=debug.mesa.panvk.g2.vt.split; LW=debug.mesa.panvk.g2.lazy.waits; UP=debug.mesa.pan.g2.idvs.store.pos; UB=debug.mesa.pan.g2.ubo.push; SP=debug.mesa.panvk.g2.barrier.skip.pairs
EV=/storage/emulated/0/Download/panvk-g2-driver-events.log
VT=debug.mesa.panvk.g2.vt.track
FD=debug.mesa.panvk.kbase.frame.fence.done
HI=debug.mesa.panvk.g2.host.import
FG=debug.mesa.panvk.g2.framegen
ALL="$FG $HI $FD $VT $UA $ZH $ZP $KB $PI $DS $HS $HP $HD $EC $UN $AR $AY $VN $LV $IG $AC $FC $CI $CB $DG $TA $TF $IS $DS $UI $EI $HM $FS $CA $FU $PD $HB $LW $SP $VS $FF $PT $PR $NG $UP $UB"
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN353_DONE; exit 3; fi
if pidof $P com.totkrecompandroid > /dev/null; then echo "game running, stop"; echo CHAIN353_DONE; exit 3; fi
if [ -n "$(pidof vulkan_unatt)" ]; then echo "leftover test process, stop"; echo CHAIN353_DONE; exit 3; fi
N=$R/drv/$tag/libvulkan_panfrost.so
[ -s $N ] || { echo "no driver"; echo CHAIN353_DONE; exit 2; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN353_DONE; exit 3; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
T0=$(cut -d. -f1 /proc/uptime)
# only lines stamped after the chain started (the kernel buffer keeps ~13 minutes)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() {
  rm -rf /storage/emulated/0/Android/data/com.totkrecompandroid/files/save-bench /storage/emulated/0/Android/data/com.totkrecompandroid/files/bench.ini
  timeout 30 am force-stop com.totkrecompandroid; timeout 30 am force-stop $P
  for p in $(pidof vulkan_unatt vulkan_vtdep); do kill -9 $p; done
  pkill -f pinfreq.sh
  for p in $ALL; do setprop $p ""; done
  echo $hi > $G/max_freq; echo $lo > $G/min_freq
  echo 9600000000 > $DD/max_freq; echo 836000000 > $DD/min_freq
  cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || cat $R/lor-orig.so > $dd/libvulkan_panfrost.so
  cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so && echo "lib restored $(stat -c '%u %g %a' $dd/libvulkan_panfrost.so)" || echo "LIB RESTORE FAILED"
  rm -f /storage/emulated/0/Download/panvk-g2-driver-events.log
  echo "props $(getprop | grep -E 'debug.mesa.*\[[^]]' | tr '\n' ' ')"
  echo "ddr $(cat $DD/min_freq) $(cat $DD/max_freq) gpu $(cat $G/max_freq) $(cat $G/min_freq)"
  echo "dmesg $(faults)"
  echo CHAIN353_DONE
}
trap restore EXIT
trap 'exit 4' INT TERM HUP
f0=$(faults); echo "faults before $f0"
mkdir -p $C
echo "== TOTK world"
timeout 30 am force-stop com.totkrecompandroid
w() { # knob label tag [env]
  kn=$1; shift; [ -n "$kn" ] && setprop $HI $kn
  sh $R/totkworld.sh gov $1 $2 $C $3
  echo "$1 faults $(faults) $(grep -o -E 'guest heap import[^:]*: [0-9]+ MB|guest heap import failed|external memory host [a-z ]*' $C/$1.log | sort -u | tr '\n' ';') $(grep '\[vk\] t=' $C/$1.log | tail -4 | head -1 | cut -c1-200)"
  for p in $ALL; do setprop $p ""; done
  [ "$(faults)" = "$f0" ] || { echo "fault in $1, stop"; exit 5; }
  grep -q totkrecomp $C/$1-focus.txt || { echo "$1: game not in front, stop"; exit 6; }; }
E=/storage/emulated/0/Android/data/com.totkrecompandroid/files
shown() { # label: frames SurfaceFlinger showed for the game's window during the sample
  ( sleep $WARM; dumpsys SurfaceFlinger --timestats -enable -clear > /dev/null
    dumpsys SurfaceFlinger | grep -m1 -o 'vsyncRate=[0-9.]* Hz' > $C/$1-hz.txt
    sleep $SAMP; dumpsys SurfaceFlinger --timestats -dump > $C/$1-sf.txt 2> /dev/null; dumpsys SurfaceFlinger --timestats -disable > /dev/null ) & }
rep() {
  logcat -d -T "$2" 2> /dev/null | grep 'panvk framegen' | sed 's/^.*panvk framegen/framegen/' > $C/$1-fg.txt
  echo "$1 log: $(head -6 $C/$1-fg.txt | tr '\n' ';' | cut -c1-900)"; tail -2 $C/$1-fg.txt
  awk '/^layerName/ {k=/totkrecomp/} k && /^(layerName|totalFrames|droppedFrames|averageFPS)/' $C/$1-sf.txt | tr '\n' ' '; echo
  echo "$1 screen $(cat $C/$1-hz.txt)"; }
GPU_PAGES=1441792; WARM=60; SAMP=30; SHOTS=" "; MOVE=; export GPU_PAGES WARM SAMP SHOTS MOVE
one() { t=$(date '+%m-%d %H:%M:%S.000'); [ -n "$2" ] && setprop $FG $2; shown $1; w "" $1 $tag $3; wait; rep $1 "$t"; }
pp() { awk '/^layerName/ {k=/totkrecomp/} /^presentToPresent histogram/ {h=k; next} h {print; h=0}' $C/$1-sf.txt | tr ' ' '\n' | grep -v '=0$' | tr '\n' ' '; echo; }
mk() { # label seconds...: how much two screenshots differ in size, a still picture would not
  l=$1; shift; for k in $*; do echo -n "$l-$k $(stat -c %s $C/$l-$k.png) $(md5sum < $C/$l-$k.png | cut -c1-8); "; done; echo; }
SB=$E/save-bench; SV=LARECOMP_SAVE_DIR=save-bench,LARECOMP_SAVE_SEED=save
WARM=85; SAMP=60; SHOTS="92 98 104 110 118 126 134"; MOVE=1400:RSTICK_RIGHT:60000
turn() { # label tag framegen env
  rm -rf $SB; t=$(date '+%m-%d %H:%M:%S.000'); [ $3 = 0 ] || setprop $FG $3; shown $1; w "" $1 $2 $SV$4; wait
  awk -v l=$1 '/^\[vk\] t=/ {t=substr($2,3)+0; if(t<87 || $4<1470) next; f=$5; n++; s+=f; if(!m||f<m)m=f; if(f>x)x=f} END {if(n) printf "%s turning: %d samples, mean %.2f, min %.1f, max %.1f fps\n",l,n,s/n,m,x}' $C/$1.log
  awk '/^layerName/ {k=/totkrecomp/} k && /^(totalFrames|averageFPS)/' $C/$1-sf.txt | tr '\n' ' '; echo; mk $1 $SHOTS
  [ $3 = 0 ] || { logcat -d -T "$t" 2> /dev/null | grep 'panvk framegen' | sed 's/^.*panvk framegen/framegen/' > $C/$1-fg.txt; grep -E 'frames/s|GPU|holds' $C/$1-fg.txt | tail -12; }; }
turn m1 $tag 0; turn v1 vendor 0; turn m2 $tag 0; turn v2 vendor 0
record() { # file: the encoder refuses some sizes while the game runs
  sleep $((WARM + 20))
  for a in "1704x1136 --bit-rate 60000000" "1280x852 --bit-rate 40000000"; do
    rm -f $1; screenrecord --time-limit 4 --size $a $1 2>&1 | grep -i -E 'fail|unable|error'
    [ -s $1 ] && { echo "recorded at $a"; break; }
  done; }
SHOTS=" "; record $C/f1.mp4 & turn f1 $tag 3; wait
SHOTS="92 112"
sed 's/^frame_rate = .*/frame_rate = unlocked/' $E/totkrecompandroid.ini > $E/bench.ini; chown $(stat -c %u:%g $E/totkrecompandroid.ini) $E/bench.ini; chmod 660 $E/bench.ini
turn x1 $tag 0 ,LARECOMP_SETTINGS=bench.ini,LARECOMP_UNLOCKED_FPS=120; turn y1 vendor 0 ,LARECOMP_SETTINGS=bench.ini,LARECOMP_UNLOCKED_FPS=120
rm -rf $SB $E/bench.ini; ls -la $C/*.mp4
