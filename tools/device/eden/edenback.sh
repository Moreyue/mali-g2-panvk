#!/system/bin/sh
# Put back the driver Eden had before the tests (files in $R/eden-before) and its driver_path; other settings stay as they are.
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; F=/storage/emulated/0/Android/data/$P/files; I=/data/data/$P/files/gpu_driver; B=$R/eden-before
[ -d $B/gpu_driver ] && [ -s $B/config.ini ] || { echo "no backup"; exit 2; }
timeout 20 am force-stop $P
o=$(stat -c %u:%g $I); c=$(ls -dZ $I | cut -d' ' -f1) # of the directory: Eden empties it when it starts with the system driver
for f in $(ls $I); do [ -e $B/gpu_driver/$f ] || { echo "not in the backup: $f"; rm -f $I/$f; }; done
for f in $(ls $B/gpu_driver); do cat $B/gpu_driver/$f > $I/$f; chown $o $I/$f; chmod 600 $I/$f; chcon $c $I/$f; done
l=$(grep '^driver_path=' $B/config.ini); sed "s|^driver_path=.*|$l|" $F/config/config.ini > $R/eden-cfg.new && cat $R/eden-cfg.new > $F/config/config.ini; rm -f $R/eden-cfg.new
for f in $(ls $B/gpu_driver); do cmp $B/gpu_driver/$f $I/$f && echo "same $f"; done
cmp $B/config.ini $F/config/config.ini && echo "config as before"; echo "$l"; z=${l#driver_path=}; ls -la $z
