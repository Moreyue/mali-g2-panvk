#!/system/bin/sh
# chain310 (exp222). PAN_G2_LINK_VARY bit 4: the varying copy of a vertex shader reads 1/W back from the position
# record for noperspective varyings instead of computing the position again (2.69 section 130). (1) picture check with
# fixtures/tiles_nopersp (W differs per vertex and pass): vendor, default, read back; deferred and early. (2) regression
# with bit 4. (3) TOTK 238.74 MHz, DDR 2750: b = default, m = bit 3 (no multiply, wrong picture: the ceiling), r = bit 4.
# exp222 and exp223: the read back is right when deferred, wrong on every pixel when early. Mode ceil skips (1) and (2)
# and runs only b and m. usage: sh chain310.sh exp223 [skip2|only1|ceil]
QP=debug.mesa.panvk.kbase.queue.prio; SL=debug.mesa.pan.g2.select.limit; VS=debug.mesa.panvk.g2.idvs.stage; FF=debug.mesa.panvk.g2.finish.noflush; SP=debug.mesa.panvk.g2.barrier.skip.pairs; NG=debug.mesa.panvk.g2.skip.noglobal; PT=debug.mesa.panvk.g2.sbw.partial; PR=debug.mesa.panvk.g2.promo.reuse
R=/data/local/tmp/mali-g2; W=$R/sgtotk; T=/storage/emulated/0/Download/panvk-totk; C=$W/c310
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core; DL=/storage/emulated/0/Download
D=/storage/emulated/0/Download/panvk-regress
P=io.github.freefrank.lostodyssey
DDRSTEP=2750000000
cd $R; tag=${1:?tag}; BS=$tag
PI=debug.mesa.panvk.g2.promo.imm; KB=debug.mesa.pan.g2.kbits; ZP=debug.mesa.panvk.g2.zs.preload; ZH=debug.mesa.panvk.g2.zs.pre.hsr; DS=debug.mesa.panvk.g2.dump.spv; UI=debug.mesa.pan.g2.uniform.if; HS=debug.mesa.panvk.g2.hsr; HP=debug.mesa.panvk.g2.hsr.pass; HD=debug.mesa.panvk.g2.hsr.discard; EC=debug.mesa.panvk.g2.empty.clear; AC=debug.mesa.panvk.g2.anb.crc; IG=debug.mesa.panvk.g2.import.group; VN=debug.mesa.panvk.g2.vary.nofs; UN=debug.mesa.pan.g2.unroll; AR=debug.mesa.pan.g2.afbc.r32; AY=debug.mesa.pan.g2.afbc.ytr; LV=debug.mesa.pan.g2.link.vary; FC=debug.mesa.panvk.g2.afbc.crc; CI=debug.mesa.panvk.g2.crc.intersect; CB=debug.mesa.panvk.g2.crc.bpp; DG=debug.mesa.panvk.g2.diagnostics; UA=debug.mesa.panvk.g2.unused.att; TA=debug.mesa.panvk.g2.trace.after.s; TF=debug.mesa.pan.g2.tex.size.fau; DS=debug.mesa.panvk.g2.dump.spv; UI=debug.mesa.pan.g2.uniform.if; IS=debug.mesa.pan.g2.isel; EI=debug.mesa.pan.g2.empty.if; HM=debug.mesa.panvk.g2.hier.mask; FS=debug.mesa.pan.g2.fau.slots; CA=debug.mesa.pan.g2.cbuf.addr; FU=debug.mesa.pan.g2.fuse.csel; PD=debug.mesa.panvk.g2.bda.widen.never; KB2=debug.mesa.pan.g2.kbits; HB=debug.mesa.panvk.g2.vt.split; LW=debug.mesa.panvk.g2.lazy.waits; UP=debug.mesa.pan.g2.idvs.store.pos; UB=debug.mesa.pan.g2.ubo.push; SP=debug.mesa.panvk.g2.barrier.skip.pairs
EV=/storage/emulated/0/Download/panvk-g2-driver-events.log
EA=debug.mesa.panvk.g2.early.vs; SV=debug.mesa.panvk.g2.skip.vary; TD=debug.mesa.panvk.g2.tsd.per.draw; VR=debug.mesa.panvk.g2.vs.regs.min; FR=debug.mesa.panvk.g2.fs.regs.min; SC=debug.mesa.panvk.g2.skip.class; VK=debug.mesa.panvk.g2.skip.vs.hash; VK2=debug.mesa.panvk.g2.skip.vs.hash2
ALL="$EA $SV $TD $VR $FR $SC $VK $VK2 $QP $SL $UA $ZH $ZP $KB $PI $DS $HS $HP $HD $EC $UN $AR $AY $VN $LV $IG $AC $FC $CI $CB $DG $TA $TF $IS $DS $UI $EI $HM $FS $CA $FU $PD $HB $LW $SP $VS $FF $PT $PR $NG $UP $UB"
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN310_DONE; exit 3; fi
if pidof $P com.totkrecompandroid > /dev/null; then echo "game running, stop"; echo CHAIN310_DONE; exit 3; fi
if [ -n "$(pidof vulkan_unatt)" ]; then echo "leftover test process, stop"; echo CHAIN310_DONE; exit 3; fi
N=$R/drv/$tag/libvulkan_panfrost.so
[ -s $N ] || { echo "no driver"; echo CHAIN310_DONE; exit 2; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN310_DONE; exit 3; }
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
  echo CHAIN310_DONE
}
trap restore EXIT
trap 'exit 4' INT TERM HUP
f0=$(faults); echo "faults before $f0"
mkdir -p $C
if [ "$2" != ceil ]; then
echo "== 1 noperspective picture check"
V=$R/vcost; bad=0
np() { # label driver linkvary early passes [extra env]
  env LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64 PAN_G2_LINK_VARY=$3 PANVK_G2_EARLY_VS=$4 MALI_G2_TILES_BINDING=2 \
    MALI_G2_TILES_VERTICES=13824 MALI_G2_TILES_PASS_INSTANCE=1 MALI_G2_TILES_TIMING=1 MALI_G2_TILES_PASSES=$5 $6 timeout 200 $V/vulkan_tiles_vc $2 \
    $R/shaders/tiles_sample_b2.comp.spv 256 256 600 37 $V/tiles_nopersp.vert.spv $V/tiles_nopersp.frag.spv > $C/np-$1.txt 2>&1
  echo "$1 $(grep -oE 'TILES_(PASS|FAIL)|render_bad=[0-9]+|render_median_us=[0-9.]+' $C/np-$1.txt | tr '\n' ' ') faults $(faults)"
  [ "$(faults)" = "$f0" ] || { echo "fault in $1, stop"; exit 5; }
  grep -q TILES_PASS $C/np-$1.txt || bad=$((bad+1))
}
np vendor /vendor/lib64/hw/vulkan.mali.so 0 0 8
np base-l $N 2 0 8; np base-e $N 2 1 8; np off-l $N 10 0 8
np rb-l $N 18 0 8; np rb-e $N 18 1 8; np rb-l64 $N 18 0 64; np rb-e64 $N 18 1 64
np rb-lnb $N 18 0 64 MALI_G2_TILES_NO_BARRIER=1; np rb-enb $N 18 1 64 MALI_G2_TILES_NO_BARRIER=1
echo "not passed: $bad (off-l is expected to fail)"
[ "$bad" = 1 ] || { echo "picture check wrong, stop"; exit 7; }
[ "$2" = only1 ] && exit 0
fi
if [ "$2" != skip2 ] && [ "$2" != ceil ]; then
echo "== 2 regress"
setprop $LV 18
sh regress.sh $tag > /dev/null 2>&1
for p in $ALL; do setprop $p ""; done
cp $D/$tag.txt $C/regress.txt
echo "regress $(grep -c ' PASS' $D/$tag.txt) pass $(grep -c -v ' PASS' $D/$tag.txt) other; faults $(faults)"; grep -v ' PASS' $D/$tag.txt | head -10
[ "$(faults)" = "$f0" ] || { echo "fault in regress, stop"; exit 5; }
fi
echo "== TOTK 238.74 MHz, DDR held at $DDRSTEP"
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
  case $2 in b1|r1|m1) cp $T/$2.png $C/ ;; esac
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
if [ "$2" = ceil ]; then
  one $F wb $BS; one $F wm $BS:$LV=10
  one $F b1 $BS; one $F m1 $BS:$LV=10; one $F m2 $BS:$LV=10; one $F b2 $BS; one $F b3 $BS; one $F m3 $BS:$LV=10
  exit 0
fi
one $F wb $BS; one $F wm $BS:$LV=10; one $F wr $BS:$LV=18
for k in 1 2 3; do one $F b$k $BS; one $F m$k $BS:$LV=10; one $F r$k $BS:$LV=18; done
