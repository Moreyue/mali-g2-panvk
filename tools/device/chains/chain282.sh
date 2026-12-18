#!/system/bin/sh
# chain282 (exp207 defaults, system governor). One profile round: FS_PROFILE=5 + DUMP_BIN=1, so the
# weighted instruction mix (analysis/unitsrc.py, movsrc.py) is taken on today's compiler instead of
# prof178 (before exp185 changed four compiler defaults). Copied to sgtotk/c282/prof.
# usage: sh chain282.sh exp207
VS=debug.mesa.panvk.g2.idvs.stage; FF=debug.mesa.panvk.g2.finish.noflush; SP=debug.mesa.panvk.g2.barrier.skip.pairs; NG=debug.mesa.panvk.g2.skip.noglobal; PT=debug.mesa.panvk.g2.sbw.partial; PR=debug.mesa.panvk.g2.promo.reuse
R=/data/local/tmp/mali-g2; W=$R/sgtotk; T=/storage/emulated/0/Download/panvk-totk; C=$W/c282
DD=/sys/class/devfreq/ddr_devfreq; G=/sys/class/devfreq/gpufreq_core; DL=/storage/emulated/0/Download
D=/storage/emulated/0/Download/panvk-regress
P=io.github.freefrank.lostodyssey
DDRSTEP=2750000000
cd $R; tag=${1:?tag}; BS=$tag
PI=debug.mesa.panvk.g2.promo.imm; KB=debug.mesa.pan.g2.kbits; ZP=debug.mesa.panvk.g2.zs.preload; ZH=debug.mesa.panvk.g2.zs.pre.hsr; DS=debug.mesa.panvk.g2.dump.spv; UI=debug.mesa.pan.g2.uniform.if; HS=debug.mesa.panvk.g2.hsr; HP=debug.mesa.panvk.g2.hsr.pass; HD=debug.mesa.panvk.g2.hsr.discard; EC=debug.mesa.panvk.g2.empty.clear; AC=debug.mesa.panvk.g2.anb.crc; IG=debug.mesa.panvk.g2.import.group; VN=debug.mesa.panvk.g2.vary.nofs; UN=debug.mesa.pan.g2.unroll; AR=debug.mesa.pan.g2.afbc.r32; AY=debug.mesa.pan.g2.afbc.ytr; LV=debug.mesa.pan.g2.link.vary; FC=debug.mesa.panvk.g2.afbc.crc; CI=debug.mesa.panvk.g2.crc.intersect; CB=debug.mesa.panvk.g2.crc.bpp; DG=debug.mesa.panvk.g2.diagnostics; UA=debug.mesa.panvk.g2.unused.att; TA=debug.mesa.panvk.g2.trace.after.s; TF=debug.mesa.pan.g2.tex.size.fau; DS=debug.mesa.panvk.g2.dump.spv; UI=debug.mesa.pan.g2.uniform.if; IS=debug.mesa.pan.g2.isel; EI=debug.mesa.pan.g2.empty.if; HM=debug.mesa.panvk.g2.hier.mask; FS=debug.mesa.pan.g2.fau.slots; CA=debug.mesa.pan.g2.cbuf.addr; FU=debug.mesa.pan.g2.fuse.csel; PD=debug.mesa.panvk.g2.bda.widen.never; KB2=debug.mesa.pan.g2.kbits; HB=debug.mesa.panvk.g2.vt.split; LW=debug.mesa.panvk.g2.lazy.waits; FP=debug.mesa.panvk.g2.fs.profile; DB=debug.mesa.panvk.g2.dump.bin; UP=debug.mesa.pan.g2.idvs.store.pos; SP=debug.mesa.panvk.g2.barrier.skip.pairs
EV=/storage/emulated/0/Download/panvk-g2-driver-events.log
ALL="$UA $ZH $ZP $KB $PI $DS $HS $HP $HD $EC $UN $AR $AY $VN $LV $IG $AC $FC $CI $CB $DG $TA $TF $IS $DS $UI $EI $HM $FS $CA $FU $PD $HB $LW $SP $VS $FF $PT $PR $NG $UP $FP $DB"
if pgrep -f 'lorbench|totkab|totkbench' > /dev/null; then echo "another chain is running"; echo CHAIN282_DONE; exit 3; fi
if pidof $P com.totkrecompandroid > /dev/null; then echo "game running, stop"; echo CHAIN282_DONE; exit 3; fi
if [ -n "$(pidof vulkan_unatt)" ]; then echo "leftover test process, stop"; echo CHAIN282_DONE; exit 3; fi
N=$R/drv/$tag/libvulkan_panfrost.so
[ -s $N ] || { echo "no driver"; echo CHAIN282_DONE; exit 2; }
dd=/data/user/0/$P/files/gpu_driver/$(grep -o '<string name="selected">[^<]*' /data/data/$P/shared_prefs/gpu_driver.xml | sed 's/.*>//')
cmp -s $R/lor-orig.so $dd/libvulkan_panfrost.so || { echo "backup mismatch"; echo CHAIN282_DONE; exit 3; }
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
  echo CHAIN282_DONE
}
trap restore EXIT
trap 'exit 4' INT TERM HUP
f0=$(faults); echo "faults before $f0"
mkdir -p $C
echo "== TOTK, system governor"
one() { # hz label spec
  # chain274 first try: the notification shade came down over the game and it ran at 4.5 fps
  input keyevent KEYCODE_WAKEUP; cmd statusbar collapse
  ( sleep 60; dumpsys window | grep -m1 'mCurrentFocus=' > $C/$2-focus.txt ) &
  sh totkab2.sh $1 $2:$3 2>&1 | grep -E "fps_mean|skipped" | cut -c1-110
  lf=$(ls -t $T/*-*.log 2>/dev/null | head -1)
  echo "$2 skipped_after60=$(grep "\[vk\] t=" $lf | awk '{for(i=1;i<=NF;i++){if($i~/^t=/)t=substr($i,3)+0; if($i=="skipped")s=$(i-1)} if(t>60) S+=s} END{print S+0}') log=$(basename $lf)"
  z=$(wc -c < $T/$2.png)
  echo "$2 shot=$z faults=$(faults)"
  for i in 1 2 3 4 5; do cp $T/$2-cnt$i.json $C/ 2>/dev/null; rm -f $T/$2-cnt$i.json; done
  [ "$z" -lt 3000000 ] && cp $T/$2.png $C/dark-$2.png
  case $2 in b1|v1) cp $T/$2.png $C/ ;; esac
  rm -f $T/$2.png
  for p in $ALL; do setprop $p ""; done
  wait
  [ "$(faults)" = "$f0" ] || { echo "fault in $2, stop"; exit 5; }
  grep -q totkrecomp $C/$2-focus.txt || { echo "$2: game not in front at 60 s ($(cat $C/$2-focus.txt)), stop"; exit 6; }
  if pidof $P > /dev/null; then echo "LOR running, stop"; exit 3; fi
}
timeout 30 am force-stop com.totkrecompandroid
F=gov
rm -rf $DL/panvk-fsprof $DL/panvk-bin; mkdir -p $DL/panvk-fsprof $DL/panvk-bin; chmod 777 $DL/panvk-fsprof $DL/panvk-bin
one $F p0 $BS:$FP=5:$DB=1
mkdir -p $C/prof; cp -r $DL/panvk-fsprof $DL/panvk-bin $C/prof/; rm -rf $DL/panvk-fsprof $DL/panvk-bin
echo "prof fsprof $(ls $C/prof/panvk-fsprof | wc -l) bins $(ls $C/prof/panvk-bin | wc -l) faults $(faults)"
