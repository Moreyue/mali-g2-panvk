#!/system/bin/sh
# Leaves Eden as it is meant to be used: this driver, asynchronous GPU emulation and presentation on, vertex buffers bound together (use_optimized_vertex_buffers,
# always on in Eden for desktops; off on Android because of old Turnip drivers), frames shown evenly (panvk.conf in Eden's folder, read by the driver for every game). usage: sh edenfinal.sh <package.zip> | undo
# Kirby and the Forgotten Land gets a settings file of its own: speed_limit=200, which only makes Eden's vsync twice as fast (hle/service/vi/conductor.cpp),
# so that a frame that comes late waits 8 ms for the next tick and not 17. It keeps itself at 60 by the clock: checked with kspeed.sh. A game that goes by
# the vsync would run twice as fast, so it is not for Eden's own settings.
# undo: the driver of eden-before, the three settings as they were before the first call, no panvk.conf, no file for Kirby.
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; F=/storage/emulated/0/Android/data/$P/files; C=$F/config/config.ini; K=$R/eden/config.before-final; O=$F/config/custom/01004D300C5AE000.ini; cd $R
[ -s eden/config.kb ] || [ -s eden/config.ecfg ] && { echo "a test holds Eden's settings, look first"; exit 2; }
line() { sed -e "s|^$1\\\\default=.*|$1\\\\default=$2|" -e "s|^$1=.*|$1=$3|" $C > eden/cfg.fin; [ -s eden/cfg.fin ] && cat eden/cfg.fin > $C; rm -f eden/cfg.fin; }
timeout 20 am force-stop $P
if [ "$1" = undo ]; then [ -s $K ] || { echo "nothing to undo"; exit 2; }
  for k in use_asynchronous_gpu_emulation async_presentation use_optimized_vertex_buffers; do line $k "$(grep "^$k.default=" $K | cut -d= -f2)" "$(grep "^$k=" $K | cut -d= -f2)"; done
  rm -f $F/panvk.conf; [ ! -e $O ] || if grep -q '^# mali-g2' $O; then rm -f $O; else echo "$O was changed since, left: speed_limit=200 in it is from here"; fi; sh edenback.sh; rm -f $K
else z=${1:?package}; [ -s $K ] || cp $C $K
  n=$(basename $z .zip); sh edeninst.sh $z $n | grep -E '^[0-9a-f]{32}'
  # The first two are also what Eden comes with: it marks them so itself at its next start.
  line use_asynchronous_gpu_emulation true true; line async_presentation true true; line use_optimized_vertex_buffers false true
  printf '# read by the Mali-G2 driver at the start of every game; delete the file to go back to its defaults\nPANVK_G2_PACE=1\n' > $F/panvk.conf
  chown $(stat -c %u:%g $F/config) $F/panvk.conf; chmod 660 $F/panvk.conf; cat $F/panvk.conf
  if [ -e $O ] && ! grep -q '^# mali-g2' $O; then echo "Kirby has settings of its own already, left as they are"; else
    printf '# mali-g2: edenfinal.sh\n\n[Core]\nspeed_limit\\use_global=false\nspeed_limit\\default=false\nspeed_limit=200\n\n[Renderer]\nuse_video_framerate\\use_global=false\nuse_video_framerate\\default=false\nuse_video_framerate=true\n' > $O
    chown $(stat -c %u:%g $F/config/custom) $O; chmod 660 $O; cat $O; fi; fi
grep -E '^(use_asynchronous_gpu_emulation|async_presentation|use_optimized_vertex_buffers|driver_path)' $C; ls -la $F/panvk.conf 2> /dev/null; diff $K $C 2> /dev/null | grep -vE 'token|username'
