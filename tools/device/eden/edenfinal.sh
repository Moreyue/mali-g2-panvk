#!/system/bin/sh
# Leaves Eden as it is meant to be used: this driver, asynchronous GPU emulation and presentation on, frames shown evenly (panvk.conf in Eden's
# folder, read by the driver for every game). usage: sh edenfinal.sh <package.zip> | undo
# undo: the driver of eden-before, the two settings as they were before the first call, no panvk.conf.
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; F=/storage/emulated/0/Android/data/$P/files; C=$F/config/config.ini; K=$R/eden/config.before-final; cd $R
[ -s eden/config.kb ] || [ -s eden/config.ecfg ] && { echo "a test holds Eden's settings, look first"; exit 2; }
line() { sed -e "s|^$1\\\\default=.*|$1\\\\default=$2|" -e "s|^$1=.*|$1=$3|" $C > eden/cfg.fin; [ -s eden/cfg.fin ] && cat eden/cfg.fin > $C; rm -f eden/cfg.fin; }
timeout 20 am force-stop $P
if [ "$1" = undo ]; then [ -s $K ] || { echo "nothing to undo"; exit 2; }
  for k in use_asynchronous_gpu_emulation async_presentation; do line $k "$(grep "^$k.default=" $K | cut -d= -f2)" "$(grep "^$k=" $K | cut -d= -f2)"; done
  rm -f $F/panvk.conf; sh edenback.sh; rm -f $K
else z=${1:?package}; [ -s $K ] || cp $C $K
  n=$(basename $z .zip); sh edeninst.sh $z $n | grep -E '^[0-9a-f]{32}'
  # Both are also what Eden comes with: it marks them so itself at its next start.
  line use_asynchronous_gpu_emulation true true; line async_presentation true true
  printf '# read by the Mali-G2 driver at the start of every game; delete the file to go back to its defaults\nPANVK_G2_PACE=1\n' > $F/panvk.conf
  chown $(stat -c %u:%g $F/config) $F/panvk.conf; chmod 660 $F/panvk.conf; cat $F/panvk.conf; fi
grep -E '^(use_asynchronous_gpu_emulation|async_presentation|driver_path)' $C; ls -la $F/panvk.conf 2> /dev/null; diff $K $C 2> /dev/null | grep -vE 'token|username'
