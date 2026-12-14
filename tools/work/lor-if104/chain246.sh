#!/system/bin/sh
# chain246: PANVK_G2_VT_SPLIT=1 (exp187). With the default quiet deferral, a render pass that
# starts while the vertex/tiler subqueue has waits on compute and fragment deferred emits both,
# so the fragment wait loses its deferral. Bit 0 emits only the non-fragment ones. chain243:
# dropping VT<-FRAG and COMPUTE<-FRAG waits outright is worth +19% at 238.74 MHz.
#   (1) vulkan_unatt modes 0-8 x4 with s under an 8-process load, then regress with s
#   (2) diagnostics gd (defaults) and gs (split=1): recstat with vtf= emit sites
#   (3) TOTK 238.74 MHz: b = exp187 defaults, s = vt.split=1, four rounds each
# usage: sh chain246.sh exp187
R=/data/local/tmp/mali-g2; W=$R/sgtotk; T=/storage/emulated/0/Download/panvk-totk; C=$W/c246
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core; DL=/storage/emulated/0/Download
D=/storage/emulated/0/Download/panvk-regress
P=io.github.freefrank.lostodyssey
DDRSTEP=2750000000
cd $R; tag=${1:?tag}
PI=debug.mesa.panvk.g2.promo.imm; KB=debug.mesa.pan.g2.kbits; ZP=debug.mesa.panvk.g2.zs.preload; ZH=debug.mesa.panvk.g2.zs.pre.hsr; DS=debug.mesa.panvk.g2.dump.spv; UI=debug.mesa.pan.g2.uniform.if; HS=debug.mesa.panvk.g2.hsr; HP=debug.mesa.panvk.g2.hsr.pass; HD=debug.mesa.panvk.g2.hsr.discard; EC=debug.mesa.panvk.g2.empty.clear; AC=debug.mesa.panvk.g2.anb.crc; IG=debug.mesa.panvk.g2.import.group; VN=debug.mesa.panvk.g2.vary.nofs; UN=debug.mesa.pan.g2.unroll; AR=debug.mesa.pan.g2.afbc.r32; AY=debug.mesa.pan.g2.afbc.ytr; LV=debug.mesa.pan.g2.link.vary; FC=debug.mesa.panvk.g2.afbc.crc; CI=debug.mesa.panvk.g2.crc.intersect; CB=debug.mesa.panvk.g2.crc.bpp; DG=debug.mesa.panvk.g2.diagnostics; UA=debug.mesa.panvk.g2.unused.att; TA=debug.mesa.panvk.g2.trace.after.s; TF=debug.mesa.pan.g2.tex.size.fau; DS=debug.mesa.panvk.g2.dump.spv; UI=debug.mesa.pan.g2.uniform.if; IS=debug.mesa.pan.g2.isel; EI=debug.mesa.pan.g2.empty.if; HM=debug.mesa.panvk.g2.hier.mask; FS=debug.mesa.pan.g2.fau.slots; CA=debug.mesa.pan.g2.cbuf.addr; FU=debug.mesa.pan.g2.fuse.csel; PD=debug.mesa.panvk.g2.bda.widen.never; KB2=debug.mesa.pan.g2.kbits; HB=debug.mesa.panvk.g2.vt.split; LW=debug.mesa.panvk.g2.lazy.waits; SP=debug.mesa.panvk.g2.barrier.skip.pairs
EV=/storage/emulated/0/Download/panvk-g2-driver-events.log
ALL="$UA $ZH $ZP $KB $PI $DS $HS $HP $HD $EC $UN $AR $AY $VN $LV $IG $AC $FC $CI $CB $DG $TA $TF $IS $DS $UI $EI $HM $FS $CA $FU $PD $HB $LW $SP"
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN246_DONE; exit 3; fi
if pidof $P com.totkrecompandroid > /dev/null; then echo "game running, stop"; echo CHAIN246_DONE; exit 3; fi
if [ -n "$(pidof vulkan_unatt)" ]; then echo "leftover test process, stop"; echo CHAIN246_DONE; exit 3; fi
N=$R/drv/$tag/libvulkan_panfrost.so
[ -s $N ] || { echo "no driver"; echo CHAIN246_DONE; exit 2; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN246_DONE; exit 3; }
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
  echo CHAIN246_DONE
}
trap restore EXIT
trap 'exit 4' INT TERM HUP
f0=$(faults); echo "faults before $f0"
mkdir -p $C
echo "== 1 load test with s"
( export LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64
  for i in 1 2 3 4 5 6 7 8; do UNATT_BENCH=1 $R/bin/vulkan_unatt $N 1024 1024 100000000 0 > /dev/null 2>&1 & done )
sleep 2
setprop $HB 1
for m in 0 1 2 3 4 5 6 7 8; do
  bad=0; i=0; while [ $i -lt 4 ]; do i=$((i+1))
    r=$(LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64 timeout 120 $R/bin/vulkan_unatt $N 256 256 20 $m 2>/dev/null | grep -o -E 'bad_a=[0-9]+ bad_b=[0-9]+ bad_z=[0-9]+')
    [ "$r" = "bad_a=0 bad_b=0 bad_z=0" ] || { bad=$((bad+1)); echo "  m$m: $r"; }
  done
  echo "m$m: fail $bad/4"
done
for p in $(pidof vulkan_unatt); do kill -9 $p; done
sleep 1; echo "left $(pidof vulkan_unatt | wc -w) faults $(faults)"
[ "$(faults)" = "$f0" ] || { echo "fault in load test, stop"; exit 5; }
setprop $HB 1
sh regress.sh $tag > /dev/null 2>&1
for p in $ALL; do setprop $p ""; done
cp $D/$tag.txt $C/regress-s.txt
echo "regress s $(grep -c ' PASS' $D/$tag.txt) pass $(grep -c -v ' PASS' $D/$tag.txt) other; faults $(faults)"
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
  case $2 in b1|s1) cp $T/$2.png $C/shot-$2.png ;; *) [ "$z" -lt 3000000 ] && cp $T/$2.png $C/dark-$2.png ;; esac
  rm -f $T/$2.png
  for p in $ALL; do setprop $p ""; done
  wait
  [ "$(faults)" = "$f0" ] || { echo "fault in $2, stop"; exit 5; }
  if pidof $P > /dev/null; then echo "LOR running, stop"; exit 3; fi
}
timeout 30 am force-stop com.totkrecompandroid
echo 836000000 > $DD/min_freq
F=238740000
HH=$tag:$HB=1
one $F w0 $tag; one $F ws $HH
echo "== 2 diagnostics: recstat (x01 = VT waits FRAG; vtf = where a deferred VT<-FRAG wait is emitted)"
for g in gd gs; do
  : > $EV; chmod 666 $EV
  if [ $g = gd ]; then one $F gd $tag:$DG=1:$TA=9999; else one $F gs $tag:$DG=1:$TA=9999:$HB=1; fi
  grep -a -E "recstat|bufwstat|latstat|submitstat" $EV | sed 's/^PANVK_G2_V1 pid=[0-9]* tid=[0-9]* //' | tail -8 | cut -c1-520 > $C/$g-diag.txt
  echo "$g diag:"; cat $C/$g-diag.txt
  rm -f $EV
done
echo "== 3 b / s"
one $F b1 $tag; one $F s1 $HH; one $F s2 $HH; one $F b2 $tag
one $F b3 $tag; one $F s3 $HH; one $F s4 $HH; one $F b4 $tag
