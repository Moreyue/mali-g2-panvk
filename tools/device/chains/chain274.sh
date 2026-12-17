#!/system/bin/sh
# chain274 (exp203, 238.74 MHz, DDR 2750). Three switches from the offline review (2.69 §97):
#   VS = PANVK_G2_IDVS_STAGE=2: RUN_IDVS2.stage = Vertex, as the vendor driver sets it (we leave 0).
#   FF = PANVK_G2_FINISH_NOFLUSH=1: no L2/LSC clean at the end of each command buffer; every kbase
#        submission already ends with a clean+invalidate on all subqueues.
#   PT = PANVK_G2_SBW_PARTIAL=1: a waiter takes only the shared-scoreboard tokens up to the one it
#        needs, and the BARRIER_SB cap only the oldest ones (instead of all of them).
#   PR = PANVK_G2_PROMO_REUSE=1: a draw with clean push uniforms keeps the previous draw's uniform
#        block when the shader and the promoted words' sources are the same and no dependency
#        was recorded in between (sbwstat promo_copy / promo_reuse count them).
#   SP = PANVK_G2_BARRIER_SKIP_PAIRS with the exp203 fix (the drain pass also counts signals the
#        IRD rule deferred), so 2 drops only VT<-FRAG, 128 only COMPUTE<-FRAG, 130 both. Unsafe,
#        measurement only.
#   (1) vulkan_unatt modes 0-8 x4 with VS=2 FF=1 PT=1 PR=1 under an 8-process load, then regress with all
#   (2) TOTK: w0 b1 s1 f1 t1 r1 pv pc pa b2 s2 f2 t2 r2 qv qc qa
#       (s = VS=2, f = FF=1, t = PT=1, r = PR=1, pv/pc/pa and qv/qc/qa = SP 2/128/130)
#   (3) diagnostics with PR=1: promo_copy / promo_reuse a second
# usage: sh chain274.sh exp203 [skip1]   (skip1: leave out stage 1)
VS=debug.mesa.panvk.g2.idvs.stage; FF=debug.mesa.panvk.g2.finish.noflush; SP=debug.mesa.panvk.g2.barrier.skip.pairs; PT=debug.mesa.panvk.g2.sbw.partial; PR=debug.mesa.panvk.g2.promo.reuse
R=/data/local/tmp/mali-g2; W=$R/sgtotk; T=/storage/emulated/0/Download/panvk-totk; C=$W/c274
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core; DL=/storage/emulated/0/Download
D=/storage/emulated/0/Download/panvk-regress
P=io.github.freefrank.lostodyssey
DDRSTEP=2750000000
cd $R; tag=${1:?tag}; BS=$tag
PI=debug.mesa.panvk.g2.promo.imm; KB=debug.mesa.pan.g2.kbits; ZP=debug.mesa.panvk.g2.zs.preload; ZH=debug.mesa.panvk.g2.zs.pre.hsr; DS=debug.mesa.panvk.g2.dump.spv; UI=debug.mesa.pan.g2.uniform.if; HS=debug.mesa.panvk.g2.hsr; HP=debug.mesa.panvk.g2.hsr.pass; HD=debug.mesa.panvk.g2.hsr.discard; EC=debug.mesa.panvk.g2.empty.clear; AC=debug.mesa.panvk.g2.anb.crc; IG=debug.mesa.panvk.g2.import.group; VN=debug.mesa.panvk.g2.vary.nofs; UN=debug.mesa.pan.g2.unroll; AR=debug.mesa.pan.g2.afbc.r32; AY=debug.mesa.pan.g2.afbc.ytr; LV=debug.mesa.pan.g2.link.vary; FC=debug.mesa.panvk.g2.afbc.crc; CI=debug.mesa.panvk.g2.crc.intersect; CB=debug.mesa.panvk.g2.crc.bpp; DG=debug.mesa.panvk.g2.diagnostics; UA=debug.mesa.panvk.g2.unused.att; TA=debug.mesa.panvk.g2.trace.after.s; TF=debug.mesa.pan.g2.tex.size.fau; DS=debug.mesa.panvk.g2.dump.spv; UI=debug.mesa.pan.g2.uniform.if; IS=debug.mesa.pan.g2.isel; EI=debug.mesa.pan.g2.empty.if; HM=debug.mesa.panvk.g2.hier.mask; FS=debug.mesa.pan.g2.fau.slots; CA=debug.mesa.pan.g2.cbuf.addr; FU=debug.mesa.pan.g2.fuse.csel; PD=debug.mesa.panvk.g2.bda.widen.never; KB2=debug.mesa.pan.g2.kbits; HB=debug.mesa.panvk.g2.vt.split; LW=debug.mesa.panvk.g2.lazy.waits; SP=debug.mesa.panvk.g2.barrier.skip.pairs
EV=/storage/emulated/0/Download/panvk-g2-driver-events.log
ALL="$UA $ZH $ZP $KB $PI $DS $HS $HP $HD $EC $UN $AR $AY $VN $LV $IG $AC $FC $CI $CB $DG $TA $TF $IS $DS $UI $EI $HM $FS $CA $FU $PD $HB $LW $SP $VS $FF $PT $PR"
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN274_DONE; exit 3; fi
if pidof $P com.totkrecompandroid > /dev/null; then echo "game running, stop"; echo CHAIN274_DONE; exit 3; fi
if [ -n "$(pidof vulkan_unatt)" ]; then echo "leftover test process, stop"; echo CHAIN274_DONE; exit 3; fi
N=$R/drv/$tag/libvulkan_panfrost.so
[ -s $N ] || { echo "no driver"; echo CHAIN274_DONE; exit 2; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN274_DONE; exit 3; }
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
  echo CHAIN274_DONE
}
trap restore EXIT
trap 'exit 4' INT TERM HUP
f0=$(faults); echo "faults before $f0"
mkdir -p $C
if [ "$2" != skip1 ]; then
echo "== 1 load test with VS=2 FF=1 PT=1 PR=1"
( export LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64
  for i in 1 2 3 4 5 6 7 8; do UNATT_BENCH=1 $R/bin/vulkan_unatt $N 1024 1024 100000000 0 > /dev/null 2>&1 & done )
sleep 2
setprop $VS 2; setprop $FF 1; setprop $PT 1; setprop $PR 1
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
setprop $VS 2; setprop $FF 1; setprop $PT 1; setprop $PR 1
sh regress.sh $tag > /dev/null 2>&1
for p in $ALL; do setprop $p ""; done
cp $D/$tag.txt $C/regress-sf.txt
echo "regress sf $(grep -c ' PASS' $D/$tag.txt) pass $(grep -c -v ' PASS' $D/$tag.txt) other; faults $(faults)"
grep -v ' PASS' $D/$tag.txt | head -10
[ "$(faults)" = "$f0" ] || { echo "fault in regress, stop"; exit 5; }
fi
echo "== 2 TOTK 238.74 MHz, DDR held at $DDRSTEP"
one() { # hz label spec
  # chain274 first try: the notification shade came down over the game and it ran at 4.5 fps
  input keyevent KEYCODE_WAKEUP; cmd statusbar collapse
  ( sleep 60; dumpsys window | grep -m1 'mCurrentFocus=' > $C/$2-focus.txt ) &
  sh $R/pinfreq.sh $DDRSTEP 112 0 $DD > /dev/null 2>&1 &
  sh totkab2.sh $1 $2:$3 2>&1 | grep -E "fps_mean|skipped" | cut -c1-110
  lf=$(ls -t $T/*-*.log 2>/dev/null | head -1)
  echo "$2 skipped_after60=$(grep "\[vk\] t=" $lf | awk '{for(i=1;i<=NF;i++){if($i~/^t=/)t=substr($i,3)+0; if($i=="skipped")s=$(i-1)} if(t>60) S+=s} END{print S+0}') log=$(basename $lf)"
  z=$(wc -c < $T/$2.png)
  echo "$2 shot=$z faults=$(faults)"
  for i in 1 2 3 4 5; do cp $T/$2-cnt$i.json $C/ 2>/dev/null; rm -f $T/$2-cnt$i.json; done
  [ "$z" -lt 3000000 ] && cp $T/$2.png $C/dark-$2.png
  rm -f $T/$2.png
  for p in $ALL; do setprop $p ""; done
  wait
  [ "$(faults)" = "$f0" ] || { echo "fault in $2, stop"; exit 5; }
  grep -q totkrecomp $C/$2-focus.txt || { echo "$2: game not in front at 60 s ($(cat $C/$2-focus.txt)), stop"; exit 6; }
  if pidof $P > /dev/null; then echo "LOR running, stop"; exit 3; fi
}
timeout 30 am force-stop com.totkrecompandroid
echo 836000000 > $DD/min_freq
F=238740000
one $F w0 $BS
one $F b1 $BS; one $F s1 $BS:$VS=2; one $F f1 $BS:$FF=1; one $F t1 $BS:$PT=1; one $F r1 $BS:$PR=1
one $F pv $BS:$SP=2; one $F pc $BS:$SP=128; one $F pa $BS:$SP=130
one $F b2 $BS; one $F s2 $BS:$VS=2; one $F f2 $BS:$FF=1; one $F t2 $BS:$PT=1; one $F r2 $BS:$PR=1
one $F qv $BS:$SP=2; one $F qc $BS:$SP=128; one $F qa $BS:$SP=130
echo "== 3 diagnostics with PR=1"
: > $EV; chmod 666 $EV
one $F rd $BS:$PR=1:$DG=1:$TA=9999
grep -a -E "sbwstat|recstat" $EV | sed 's/^PANVK_G2_V1 pid=[0-9]* tid=[0-9]* //' | tail -8 | cut -c1-520 > $C/rd-diag.txt
echo "rd diag:"; cat $C/rd-diag.txt
rm -f $EV
