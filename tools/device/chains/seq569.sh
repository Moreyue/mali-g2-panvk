#!/system/bin/sh
# Compressed colour targets by default (g2.afbc.storage=3, no recording thread in Eden): the test for it with every kind of
# recording thread asked for, many small draws for the tiler heap, a short run of random programs; then the package is installed
# for use and Kirby runs on a warm tablet with the system's governor. usage: [NAME=<file name of the package in Eden>] [SYN=0] [MIN=25] [N=30] sh seq569.sh <tag> [prop=value...]
R=/data/local/tmp/mali-g2; cd $R; t=$1; shift; O=sgtotk/seq569.txt; : > $O; P=com.miHoYo.Yuanshen.nightly
D=drv/$t/libvulkan_panfrost.so; export LD_LIBRARY_PATH=/vendor/lib64:/vendor/lib64/egl:/system/lib64
timeout 20 am force-stop $P; sleep 2; dmesg -c > /dev/null
if [ "$SYN" != 0 ]; then
  sto() { l="$*"; T0=$(date '+%m-%d %H:%M:%S.000'); r=$(env "$@" timeout 300 bin/vulkan_afbcsto $D ${S:-1} 2>&1 | tail -1)
    echo "afbcsto $l seed ${S:-1}: $r | decompressed $(logcat -d -T "$T0" | grep -c 'no longer compressed'), in a pass $(logcat -d -T "$T0" | grep -c 'in a render pass)')" >> $O; }
  for S in 1 2 3; do sto X=0; sto PANVK_G2_RECORD_THREAD=2; done; S=4
  sto PANVK_G2_RECORD_THREAD=1; sto PANVK_G2_AFBC_STORAGE=2; sto PANVK_G2_AFBC_STORAGE=0; sto PANVK_G2_AFBC_STORAGE=0 PANVK_G2_RECORD_THREAD=2; sto PANVK_G2_AFBC_STORAGE=1
  echo "bigtiler $(timeout 900 bin/vulkan_bigtiler $D 1 2>&1 | tail -1)" >> $O
  T=$t S=${SEED:-56900} N=${N:-30} sh fzn.sh; awk '/^####/ {m = $0; next} {l[m] = $0} END {for (m in l) print m ": " l[m]}' sgtotk/fz/$t.txt | sort >> $O
  echo "dmesg $(dmesg | grep -ciE 'page fault|gpu reset|CS FATAL|FATAL_CS|timed out')" >> $O
  echo SYN_DONE >> $O; fi
[ "${MIN:-25}" = 0 ] || { unset LD_LIBRARY_PATH; z=$(ls -t /storage/emulated/0/mali-g2-sync/drv/$t.zip); n=${NAME:-$t}; cp $z eden/$n.zip; sh edenfinal.sh eden/$n.zip | head -1 >> $O
  sh klong.sh final569 ${MIN:-25} "$@" >> $O 2>&1; }
echo SEQ569_DONE >> $O
