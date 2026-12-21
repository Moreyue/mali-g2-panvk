#!/system/bin/sh
# Put the driver package $1 (a zip already on the tablet) into Eden's driver slot; the state before goes to $R/eden-before once
# (move an old eden-before away first: it must hold the user's current driver).
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; F=/storage/emulated/0/Android/data/$P/files; I=/data/data/$P/files/gpu_driver
z=${1:?zip}; n=${2:?name}; [ -s $z ] || { echo "no $z"; exit 2; }; case $z in /*) ;; *) z=$(pwd)/$z;; esac # unzip runs in another directory
timeout 20 am force-stop $P; B=$R/eden-before
if [ ! -d $B ]; then mkdir -p $B; cp -p $F/config/config.ini $B/; cp -rp $I $B/gpu_driver; ls -laR $B; fi
cp $z $F/gpu_drivers/$n.zip; chown $(stat -c %u:%g $F/gpu_drivers) $F/gpu_drivers/$n.zip; chmod 660 $F/gpu_drivers/$n.zip
o=$(stat -c %u:%g $I/libvulkan_panfrost.so); c=$(ls -Z $I/libvulkan_panfrost.so | cut -d' ' -f1)
t=$R/eden-unz; rm -rf $t; mkdir $t; (cd $t && unzip -o -q $z && [ -s libvulkan_panfrost.so ] || { echo "unzip failed, slot untouched"; exit 3; }; for f in *; do cat $f > $I/$f; chown $o $I/$f; chmod 600 $I/$f; chcon $c $I/$f; done) || { rm -rf $t; exit 3; }; rm -rf $t
# Edit the live config (the user may have changed other settings since the backup), only the driver_path line.
sed "s|^driver_path=.*|driver_path=$F/gpu_drivers/$n.zip|" $F/config/config.ini > $R/eden-cfg.new; cat $R/eden-cfg.new > $F/config/config.ini; rm $R/eden-cfg.new
ls -laZ $I; md5sum $I/libvulkan_panfrost.so; grep '^driver_path=' $F/config/config.ini; diff $B/config.ini $F/config/config.ini
