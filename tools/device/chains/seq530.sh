#!/system/bin/sh
# Do Eden's own settings take load off its GPU and recording threads? Kirby, asynchronous GPU emulation and presentation on, at
# the clock limits of a warm tablet, 2 minutes each: as it is, with extended dynamic state (a minute first to build pipelines),
# without the inner CPU invalidation, with optimized vertex buffers, as it is. The settings and the game's shader cache are put back.
# usage: [WAIT=file:marker] sh seq530.sh <tag> [cfg.key=value | prop=value ...]     results: sgtotk/seq530.txt, sgtotk/long530*.txt
R=/data/local/tmp/mali-g2; cd $R; O=sgtotk/seq530.txt; : > $O; P=com.miHoYo.Yuanshen.nightly; K=eden/shaders530
S=/storage/emulated/0/Android/data/$P/files/cache/shader/01004d300c5ae000
if [ -n "$WAIT" ]; then while ! grep -q "${WAIT#*:}" ${WAIT%%:*} 2>/dev/null; do sleep 5; done; unset WAIT; fi
[ -e $K ] && { echo "$K is there: a run was killed, put it back first" >> $O; echo SEQ530_DONE >> $O; exit 2; }
t=$1; shift; timeout 20 am force-stop $P; sh edeninst.sh eden/$t.zip $t | grep -E '^[0-9a-f]{32}' >> $O
mkdir $K && cp $S/vulkan.bin $S/vulkan_pipelines.bin $K/ || { echo "no copy of the shader cache" >> $O; echo SEQ530_DONE >> $O; exit 2; }
fin() { timeout 20 am force-stop $P; sleep 1; for f in vulkan.bin vulkan_pipelines.bin; do cat $K/$f > $S/$f; cmp $K/$f $S/$f || exit; done; rm -r $K; echo SEQ530_DONE >> $O; }
trap fin EXIT; trap 'exit 4' INT TERM HUP
run() { l=long530$1; n=$2; shift 2; w=0; while [ $(sh touched.sh) -lt 60 ] && [ $w -lt 20 ]; do w=$((w + 1)); sleep 20; done; sleep 15
  CAP=1968000 CAP8=2044800 sh ecfg.sh -- sh klong.sh $l $n cfg.use_asynchronous_gpu_emulation=true cfg.async_presentation=true "$@" > sgtotk/$l.txt 2>&1
  echo "$(date +%T) $l $*" >> $O; grep -E '^(min|dmesg|pace|touched|Eden)' sgtotk/$l.txt >> $O; }
E="cfg.dyna_state=3 cfg.vertex_input_dynamic_state=true"
run a1 2 "$@"; run w1 1 $E "$@"; run eds 2 $E "$@"; run inv 2 cfg.skip_cpu_inner_invalidation=true "$@"; run opt 2 cfg.use_optimized_vertex_buffers=true "$@"; run a2 2 "$@"
