#!/system/bin/sh
# chain339 (exp241): TOTKDroid's own frame generation (LSFG, the user's Lossless.dll in the app's files folder) in the
# world. Governor throughout, the user's settings file untouched (LARECOMP_LSFG* over it). o off, g 2x at 75% flow,
# h 2x at 50%, v vendor 2x, m 2x walking on a scratch save with a short screen recording for the picture.
# Shown frames: SurfaceFlinger's timestats for the game's layer. usage: sh chain339.sh exp241
VS=debug.mesa.panvk.g2.idvs.stage; FF=debug.mesa.panvk.g2.finish.noflush; SP=debug.mesa.panvk.g2.barrier.skip.pairs; NG=debug.mesa.panvk.g2.skip.noglobal; PT=debug.mesa.panvk.g2.sbw.partial; PR=debug.mesa.panvk.g2.promo.reuse
R=/data/local/tmp/mali-g2; W=$R/sgtotk; T=/storage/emulated/0/Download/panvk-totk; C=$W/c339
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
ALL="$HI $FD $VT $UA $ZH $ZP $KB $PI $DS $HS $HP $HD $EC $UN $AR $AY $VN $LV $IG $AC $FC $CI $CB $DG $TA $TF $IS $DS $UI $EI $HM $FS $CA $FU $PD $HB $LW $SP $VS $FF $PT $PR $NG $UP $UB"
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN339_DONE; exit 3; fi
if pidof $P com.totkrecompandroid > /dev/null; then echo "game running, stop"; echo CHAIN339_DONE; exit 3; fi
if [ -n "$(pidof vulkan_unatt)" ]; then echo "leftover test process, stop"; echo CHAIN339_DONE; exit 3; fi
N=$R/drv/$tag/libvulkan_panfrost.so
[ -s $N ] || { echo "no driver"; echo CHAIN339_DONE; exit 2; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN339_DONE; exit 3; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
T0=$(cut -d. -f1 /proc/uptime)
# only lines stamped after the chain started (the kernel buffer keeps ~13 minutes)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() {
  rm -rf /storage/emulated/0/Android/data/com.totkrecompandroid/files/save-bench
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
  echo CHAIN339_DONE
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
[ -s $E/Lossless.dll ] || { echo "no Lossless.dll"; exit 2; }
shown() { # label: frames SurfaceFlinger showed for the game's window during the sample
  ( sleep $WARM; dumpsys SurfaceFlinger --timestats -enable -clear > /dev/null
    sleep $SAMP; dumpsys SurfaceFlinger --timestats -dump > $C/$1-sf.txt 2> /dev/null; dumpsys SurfaceFlinger --timestats -disable > /dev/null ) & }
rep() {
  echo "$1 lsfg $(grep -o '\[lsfg\].*' $C/$1.log | sort | uniq -c | sort -rn | head -5 | tr '\n' ';' | cut -c1-500) $(grep -o 'the window asks for.*' $C/$1.log | tail -1)"
  awk '/^layerName/ {k=/totkrecomp/} k && /^(layerName|totalFrames|droppedFrames|averageFPS)/' $C/$1-sf.txt | tr '\n' ' '; echo; }
GPU_PAGES=1441792; WARM=60; SAMP=40; SHOTS=95; MOVE=; export GPU_PAGES WARM SAMP SHOTS MOVE
L=LARECOMP_LSFG=1,LARECOMP_LSFG_MULT=2
one() { shown $1; w "" $1 $2 $3; wait; rep $1; }
for k in 1 2 3; do one o$k $tag LARECOMP_LSFG=0; one g$k $tag $L,LARECOMP_LSFG_FLOW=75; one h$k $tag $L,LARECOMP_LSFG_FLOW=50; done
one v1 vendor $L,LARECOMP_LSFG_FLOW=75
echo "== walking, picture"
m=2600; s=2600:STICK_UP:600
while [ $m -lt 9000 ]; do m=$((m+900)); s=$s,$m:STICK_LEFT:150,$((m+200)):STICK_UP:500; done
SB=$E/save-bench; rm -rf $SB
MOVE=$s; ( sleep $((WARM + SAMP - 6)); screenrecord --time-limit 4 --size 1704x1136 --bit-rate 60000000 $C/m1.mp4 ) &
one m1 $tag $L,LARECOMP_LSFG_FLOW=75,LARECOMP_SAVE_DIR=save-bench,LARECOMP_SAVE_SEED=save
rm -rf $SB; ls -la $C/m1.mp4
