#!/system/bin/sh
# chain252: PAN_G2_UNROLL=1 at 238.74 MHz, DDR 2750. Bit 0 keeps sampling loops with an early exit
# (SMAA edge search) as loops. 2.69 §14 measured it at 412.8 MHz, where the GPU was not saturated, so
# that "no gain" does not hold (§74). The hot shader 3a73c962 (6% of fragment samples in prof178)
# runs up to 8 unconditional BRANCHes in a row after each early exit of the unrolled loop.
#   0. profile run with the base spec: FS_PROFILE=5 + DUMP_BIN=1, copied to c252/prof
#   1. regress with u, then w0/wu warm, b1 u1 u2 b2 b3 u3 u4 b4
# usage: sh chain252.sh <base spec>   e.g. exp191 or exp191:debug.mesa.pan.g2.isel=655615
R=/data/local/tmp/mali-g2; W=$R/sgtotk; T=/storage/emulated/0/Download/panvk-totk; C=$W/c252
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core; DL=/storage/emulated/0/Download
D=/storage/emulated/0/Download/panvk-regress
P=io.github.freefrank.lostodyssey
DDRSTEP=2750000000
cd $R; BS=${1:?base spec}; tag=${BS%%:*}; BP=$(echo "$BS" | cut -s -d: -f2- | tr : " ")
PI=debug.mesa.panvk.g2.promo.imm; KB=debug.mesa.pan.g2.kbits; ZP=debug.mesa.panvk.g2.zs.preload; ZH=debug.mesa.panvk.g2.zs.pre.hsr; DS=debug.mesa.panvk.g2.dump.spv; UI=debug.mesa.pan.g2.uniform.if; HS=debug.mesa.panvk.g2.hsr; HP=debug.mesa.panvk.g2.hsr.pass; HD=debug.mesa.panvk.g2.hsr.discard; EC=debug.mesa.panvk.g2.empty.clear; AC=debug.mesa.panvk.g2.anb.crc; IG=debug.mesa.panvk.g2.import.group; VN=debug.mesa.panvk.g2.vary.nofs; UN=debug.mesa.pan.g2.unroll; AR=debug.mesa.pan.g2.afbc.r32; AY=debug.mesa.pan.g2.afbc.ytr; LV=debug.mesa.pan.g2.link.vary; FC=debug.mesa.panvk.g2.afbc.crc; CI=debug.mesa.panvk.g2.crc.intersect; CB=debug.mesa.panvk.g2.crc.bpp; DG=debug.mesa.panvk.g2.diagnostics; UA=debug.mesa.panvk.g2.unused.att; TA=debug.mesa.panvk.g2.trace.after.s; TF=debug.mesa.pan.g2.tex.size.fau; DS=debug.mesa.panvk.g2.dump.spv; UI=debug.mesa.pan.g2.uniform.if; IS=debug.mesa.pan.g2.isel; EI=debug.mesa.pan.g2.empty.if; HM=debug.mesa.panvk.g2.hier.mask; FS=debug.mesa.pan.g2.fau.slots; CA=debug.mesa.pan.g2.cbuf.addr; FU=debug.mesa.pan.g2.fuse.csel; PD=debug.mesa.panvk.g2.bda.widen.never; KB2=debug.mesa.pan.g2.kbits; MP=debug.mesa.pan.g2.mediump; FW=debug.mesa.pan.g2.fold.frag.w; L3=debug.mesa.pan.g2.lut3; GV=debug.mesa.pan.g2.gcm.vn
EV=/storage/emulated/0/Download/panvk-g2-driver-events.log
ALL="$UA $ZH $ZP $KB $PI $DS $HS $HP $HD $EC $UN $AR $AY $VN $LV $IG $AC $FC $CI $CB $DG $TA $TF $IS $DS $UI $EI $HM $FS $CA $FU $PD $MP $FW $L3 $GV"
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN252_DONE; exit 3; fi
if pidof $P com.totkrecompandroid > /dev/null; then echo "game running, stop"; echo CHAIN252_DONE; exit 3; fi
if [ -n "$(pidof vulkan_unatt)" ]; then echo "leftover test process, stop"; echo CHAIN252_DONE; exit 3; fi
N=$R/drv/$tag/libvulkan_panfrost.so
[ -s $N ] || { echo "no driver"; echo CHAIN252_DONE; exit 2; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN252_DONE; exit 3; }
lo=$(cat $G/min_freq); hi=$(cat $G/max_freq)
T0=$(cut -d. -f1 /proc/uptime)
# only lines stamped after the chain started (the kernel buffer keeps ~13 minutes)
faults() { dmesg | grep -v -E '\[wlan\]|Untracked process|mi_lb_do_compile|Process delayed fence' | grep -i -E 'page fault|device lost|gpu reset|soft.reset|timed out|timeout|CS FATAL|FATAL_CS' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}'; }
restore() {
  timeout 30 am force-stop com.totkrecompandroid; timeout 30 am force-stop $P
  for p in $(pidof vulkan_unatt); do kill -9 $p; done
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
  echo CHAIN252_DONE
}
trap restore EXIT
trap 'exit 4' INT TERM HUP
f0=$(faults); echo "faults before $f0"
mkdir -p $C
echo "== 0 profile"
DL=/storage/emulated/0/Download
rm -rf $DL/panvk-fsprof $DL/panvk-bin; mkdir -p $DL/panvk-fsprof $DL/panvk-bin; chmod 777 $DL/panvk-fsprof $DL/panvk-bin
timeout 30 am force-stop com.totkrecompandroid
sh totkab2.sh gov p0:$BS:debug.mesa.panvk.g2.fs.profile=5:debug.mesa.panvk.g2.dump.bin=1:TOTK_GPU_LIMIT_PAGES=786432 2>&1 | grep -E "fps_mean|skipped" | cut -c1-110
for p in $ALL debug.mesa.panvk.g2.fs.profile debug.mesa.panvk.g2.dump.bin; do setprop $p ""; done
rm -f $T/p0.png $T/p0-cnt*.json
mkdir -p $C/prof; cp -r $DL/panvk-fsprof $DL/panvk-bin $C/prof/; rm -rf $DL/panvk-fsprof $DL/panvk-bin
echo "prof fsprof $(ls $C/prof/panvk-fsprof | wc -l) bins $(ls $C/prof/panvk-bin | wc -l) faults $(faults)"
[ "$(faults)" = "$f0" ] || { echo "fault in profile, stop"; exit 5; }
echo "== 1 regress with u"
for kv in $BP; do setprop ${kv%%=*} ${kv#*=}; done
setprop $UN 1
sh regress.sh $tag > /dev/null 2>&1
for p in $ALL; do setprop $p ""; done
cp $D/$tag.txt $C/regress-u.txt
echo "regress u $(grep -c ' PASS' $D/$tag.txt) pass $(grep -c -v ' PASS' $D/$tag.txt) other; faults $(faults)"
grep -v ' PASS' $D/$tag.txt | head -10
[ "$(faults)" = "$f0" ] || { echo "fault in regress, stop"; exit 5; }
echo "== 2 TOTK 238.74 MHz, DDR held at $DDRSTEP"
one() { # hz label spec
  sh $R/pinfreq.sh $DDRSTEP 112 0 $DD > /dev/null 2>&1 &
  sh totkab2.sh $1 $2:$3 2>&1 | grep -E "fps_mean|skipped" | cut -c1-110
  lf=$(ls -t $T/*-*.log 2>/dev/null | head -1)
  echo "$2 skipped_after60=$(grep "\[vk\] t=" $lf | awk '{for(i=1;i<=NF;i++){if($i~/^t=/)t=substr($i,3)+0; if($i=="skipped")s=$(i-1)} if(t>60) S+=s} END{print S+0}') log=$(basename $lf)"
  z=$(wc -c < $T/$2.png)
  echo "$2 shot=$z faults=$(faults)"
  for i in 1 2 3 4 5; do cp $T/$2-cnt$i.json $C/ 2>/dev/null; rm -f $T/$2-cnt$i.json; done
  case $2 in b1|u1) cp $T/$2.png $C/shot-$2.png ;; *) [ "$z" -lt 3000000 ] && cp $T/$2.png $C/dark-$2.png ;; esac
  rm -f $T/$2.png
  for p in $ALL; do setprop $p ""; done
  wait
  [ "$(faults)" = "$f0" ] || { echo "fault in $2, stop"; exit 5; }
  if pidof $P > /dev/null; then echo "LOR running, stop"; exit 3; fi
}
timeout 30 am force-stop com.totkrecompandroid
echo 836000000 > $DD/min_freq
F=238740000
UU=$BS:$UN=1
one $F w0 $BS; one $F wu $UU
one $F b1 $BS; one $F u1 $UU; one $F u2 $UU; one $F b2 $BS
one $F b3 $BS; one $F u3 $UU; one $F u4 $UU; one $F b4 $BS
