#!/system/bin/sh
# chain235: exp184. c = PAN_G2_CBUF_ADDR=1 (constant buffer word addresses folded so the words of
# one vec4 are read at once; skinning vertex shaders 957 -> 348 instructions in replay). h = PANVK_G2_HIER_MASK=172 (tiler hierarchy mask 0xAC, as the vendor driver
# writes for TOTK's passes; we write 0; per triangle ITER_TILER_ACTIVE 5.86 for us, 3.99 vendor).
# f = PAN_G2_FAU_SLOTS=128 (128 FAU slots instead of 64; 32 TOTK shaders, 14 of them vertex
# shaders, fill 64 and read the rest of their UBO words with LD_PKA).
# (1) regress with h + f + c. (2) TOTK 412.8 MHz, DDR 2750: warm-ups, rounds b h f c / c f h b
# twice, vendor v1. (3) LOR, DDR top: b cf cf b.
# usage: sh chain235.sh exp184
R=/data/local/tmp/mali-g2; W=$R/sgtotk; T=/storage/emulated/0/Download/panvk-totk; C=$W/c235
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core; DL=/storage/emulated/0/Download
D=/storage/emulated/0/Download/panvk-regress
P=io.github.freefrank.lostodyssey
DDRSTEP=2750000000
cd $R; tag=${1:?tag}
PI=debug.mesa.panvk.g2.promo.imm; KB=debug.mesa.pan.g2.kbits; ZP=debug.mesa.panvk.g2.zs.preload; ZH=debug.mesa.panvk.g2.zs.pre.hsr; DS=debug.mesa.panvk.g2.dump.spv; UI=debug.mesa.pan.g2.uniform.if; HS=debug.mesa.panvk.g2.hsr; HP=debug.mesa.panvk.g2.hsr.pass; HD=debug.mesa.panvk.g2.hsr.discard; EC=debug.mesa.panvk.g2.empty.clear; AC=debug.mesa.panvk.g2.anb.crc; IG=debug.mesa.panvk.g2.import.group; VN=debug.mesa.panvk.g2.vary.nofs; UN=debug.mesa.pan.g2.unroll; AR=debug.mesa.pan.g2.afbc.r32; AY=debug.mesa.pan.g2.afbc.ytr; LV=debug.mesa.pan.g2.link.vary; FC=debug.mesa.panvk.g2.afbc.crc; CI=debug.mesa.panvk.g2.crc.intersect; CB=debug.mesa.panvk.g2.crc.bpp; DG=debug.mesa.panvk.g2.diagnostics; UA=debug.mesa.panvk.g2.unused.att; TA=debug.mesa.panvk.g2.trace.after.s; TF=debug.mesa.pan.g2.tex.size.fau; DS=debug.mesa.panvk.g2.dump.spv; UI=debug.mesa.pan.g2.uniform.if; IS=debug.mesa.pan.g2.isel; EI=debug.mesa.pan.g2.empty.if; HM=debug.mesa.panvk.g2.hier.mask; FS=debug.mesa.pan.g2.fau.slots; CA=debug.mesa.pan.g2.cbuf.addr
EV=/storage/emulated/0/Download/panvk-g2-driver-events.log
ALL="$UA $ZH $ZP $KB $PI $DS $HS $HP $HD $EC $UN $AR $AY $VN $LV $IG $AC $FC $CI $CB $DG $TA $TF $IS $DS $UI $EI $HM $FS $CA"
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN235_DONE; exit 3; fi
if pidof $P com.totkrecompandroid > /dev/null; then echo "game running, stop"; echo CHAIN235_DONE; exit 3; fi
if [ -n "$(pidof vulkan_unatt)" ]; then echo "leftover test process, stop"; echo CHAIN235_DONE; exit 3; fi
N=$R/drv/$tag/libvulkan_panfrost.so
[ -s $N ] || { echo "no driver"; echo CHAIN235_DONE; exit 2; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN235_DONE; exit 3; }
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
  echo CHAIN235_DONE
}
trap restore EXIT
trap 'exit 4' INT TERM HUP
f0=$(faults); echo "faults before $f0"
mkdir -p $C
echo "== 1 regress with h + f + c"
setprop $HM 172; setprop $FS 128; setprop $CA 1
sh regress.sh $tag > /dev/null 2>&1
for p in $ALL; do setprop $p ""; done
cp $D/$tag.txt $C/regress-h.txt
echo "regress $(grep -c ' PASS' $D/$tag.txt) pass $(grep -c -v ' PASS' $D/$tag.txt) other; faults $(faults)"
[ "$(faults)" = "$f0" ] || { echo "fault in regress, stop"; exit 5; }
echo "== 2 TOTK 412.8 MHz, DDR held at $DDRSTEP"
one() { # hz label spec
  sh $R/pinfreq.sh $DDRSTEP 112 0 $DD > /dev/null 2>&1 &
  sh totkab2.sh $1 $2:$3 2>&1 | grep -E "fps_mean|skipped" | cut -c1-110
  z=$(wc -c < $T/$2.png)
  echo "$2 shot=$z faults=$(faults)"
  for i in 1 2 3 4 5; do cp $T/$2-cnt$i.json $C/ 2>/dev/null; rm -f $T/$2-cnt$i.json; done
  case $2 in h1|f1|c1|b1|v1) cp $T/$2.png $C/shot-$2.png ;; *) [ "$z" -lt 3000000 ] && cp $T/$2.png $C/dark-$2.png ;; esac
  rm -f $T/$2.png
  for p in $ALL; do setprop $p ""; done
  wait
  [ "$(faults)" = "$f0" ] || { echo "fault in $2, stop"; exit 5; }
  if pidof $P > /dev/null; then echo "LOR running, stop"; exit 3; fi
}
timeout 30 am force-stop com.totkrecompandroid
echo 836000000 > $DD/min_freq
HH=$tag:$HM=172; FF=$tag:$FS=128; CC=$tag:$CA=1
one 412800000 w0 $tag
one 412800000 wh $HH
one 412800000 wf $FF
one 412800000 wc $CC
one 412800000 b1 $tag; one 412800000 h1 $HH; one 412800000 f1 $FF; one 412800000 c1 $CC
one 412800000 c2 $CC; one 412800000 f2 $FF; one 412800000 h2 $HH; one 412800000 b2 $tag
one 412800000 b3 $tag; one 412800000 h3 $HH; one 412800000 f3 $FF; one 412800000 c3 $CC
one 412800000 c4 $CC; one 412800000 f4 $FF; one 412800000 h4 $HH; one 412800000 b4 $tag
one 412800000 v1 vendor
timeout 30 am force-stop com.totkrecompandroid
echo $hi > $G/max_freq; echo $lo > $G/min_freq
echo "== 3 LOR ABBA"
lb() { # label props...
  l=$1; shift
  LOR_DDR=1 LOR_CNT=1 sh lorbench.sh $l $tag 60 30 "$@" 2>&1 | tail -1
  cp $DL/panvk-lor/$l-cnt.json $C/ 2>/dev/null
  case $l in lf1) cp $DL/panvk-lor/$l-end.png $C/shot-$l.png 2>/dev/null ;; esac
  rm -f $DL/panvk-lor/$l-end.png $DL/panvk-lor/$l-cnt.json
  for p in $ALL; do setprop $p ""; done
  echo "$l faults $(faults)"
  [ "$(faults)" = "$f0" ] || { echo "fault in $l, stop"; exit 5; }
}
RP="$FS=128 $CA=1"
lb lw1 $RP
lb lb1
lb lf1 $RP
lb lf2 $RP
lb lb2
timeout 30 am force-stop com.totkrecompandroid
echo $hi > $G/max_freq; echo $lo > $G/min_freq
ls $C | tr '\n' ' '; echo
