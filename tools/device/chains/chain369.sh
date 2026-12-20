#!/system/bin/sh
# chain369: what PANVK_G2_IMPORT_CLEAN costs in TOTK's world: turning the camera without the frame limit, o = exp250,
# n = exp252 (w1 warms the caches up), then d1 = exp252 at the default settings.
# usage: sh chain369.sh exp252
VS=debug.mesa.panvk.g2.idvs.stage; FF=debug.mesa.panvk.g2.finish.noflush; SP=debug.mesa.panvk.g2.barrier.skip.pairs; NG=debug.mesa.panvk.g2.skip.noglobal; PT=debug.mesa.panvk.g2.sbw.partial; PR=debug.mesa.panvk.g2.promo.reuse
R=/data/local/tmp/mali-g2; W=$R/sgtotk; T=/storage/emulated/0/Download/panvk-totk; C=$W/c369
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
IC=debug.mesa.panvk.g2.import.clean
ALL="$IC $FG $HI $FD $VT $UA $ZH $ZP $KB $PI $DS $HS $HP $HD $EC $UN $AR $AY $VN $LV $IG $AC $FC $CI $CB $DG $TA $TF $IS $DS $UI $EI $HM $FS $CA $FU $PD $HB $LW $SP $VS $FF $PT $PR $NG $UP $UB"
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN369_DONE; exit 3; fi
if pidof $P com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo "game running, stop"; echo CHAIN369_DONE; exit 3; fi
if [ -n "$(pidof vulkan_unatt)" ]; then echo "leftover test process, stop"; echo CHAIN369_DONE; exit 3; fi
N=$R/drv/$tag/libvulkan_panfrost.so
[ -s $N ] || { echo "no driver"; echo CHAIN369_DONE; exit 2; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN369_DONE; exit 3; }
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
  echo CHAIN369_DONE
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
rec() { # label first-second part-seconds names...: recordings one after another
  l=$1; sleep $2; n=$3; shift 3
  for k in $*; do screenrecord --time-limit $n --size 1704x1136 --bit-rate 12000000 $C/$l-$k.mp4 2>&1 | grep -i -E 'fail|unable|error'; grep '\[vk\] t=' $(ls -t $T/*-*.log | head -1) | tail -1 | cut -c1-60 | sed "s/^/$l-$k end /"; done; }
run() { # label tag move env
  rm -rf $SB; MOVE=$3; w "" $1 $2 $SV$4; }
SHOTS=" "; MV=1400:STICK_UP:60000
sk() { # label: draws skipped and pipelines built per two seconds from the world on, and the longest frame
  echo "$1 cache $(grep -c 'vk-cache. ignoring' $C/$1.log) ignored, skipped $(grep '^\[vk\] t=' $C/$1.log | awk '{for(i=1;i<=NF;i++){if($i=="frame")f=$(i+1);if($i=="max"){m=$(i+1);sub("ms","",m)}if($i=="skipped,")k=$(i-1);if($i=="compile")c=$(i+1)} if(f>1400){s+=k;q+=c;if(m+0>x)x=m+0;if(m+0>40)y++;n++}} END {print s+0, "built", q+0, "longest frame", x, "ms, periods over 40 ms", y+0, "of", n}')"; }
WARM=60; SAMP=20
WARM=85; SAMP=60; MV=1400:RSTICK_RIGHT:60000
E_=,LARECOMP_SETTINGS=bench.ini,LARECOMP_UNLOCKED_FPS=120
sed 's/^frame_rate = .*/frame_rate = unlocked/' $E/totkrecompandroid.ini > $E/bench.ini; chown $(stat -c %u:%g $E/totkrecompandroid.ini) $E/bench.ini; chmod 660 $E/bench.ini
turn() { # label tag env
  run $1 $2 $MV $3
  awk -v l=$1 '/^\[vk\] t=/ {t=substr($2,3)+0; if(t<87 || $4<1470) next; f=$5; n++; s+=f; if(!m||f<m)m=f; if(f>x)x=f} END {if(n) printf "%s turning: %d samples, mean %.2f, min %.1f, max %.1f fps\n",l,n,s/n,m,x}' $C/$1.log; }
turn w1 $tag $E_; turn o1 exp250 $E_; turn n1 $tag $E_; turn o2 exp250 $E_; turn n2 $tag $E_
turn d1 $tag
rm -rf $SB $E/bench.ini
