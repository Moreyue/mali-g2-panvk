#!/bin/sh
# Send builds/<tag>/<newest zip> to the tablet via Syncthing and unpack into $R/drv/<name>.
# usage: sh tools/st-send.sh <tag> [name]
export MSYS_NO_PATHCONV=1
cd "$(dirname "$0")/.."
tag=${1:?tag}; name=${2:-$1}; case $name in */*|.*) echo "bad name $name"; exit 2;; esac; ls tools/work/builds/$tag/*.zip > /dev/null || exit 2 # $name goes into an rm -rf on the tablet
S=${ADB_SERIAL:-$(adb devices | awk '/^100\.126\.137\.8:[0-9]+\tdevice/ {print $1; exit}')}; [ -n "$S" ] || { echo "tablet not connected (adb connect 100.126.137.8:<port>)"; exit 2; }; A="adb -s $S"
z=$(ls -t tools/work/builds/$tag/*.zip | head -1)
cp "$z" /c/Users/freefrank/mali-g2-sync/drv/$name.zip
m=$(md5sum /c/Users/freefrank/mali-g2-sync/drv/$name.zip | cut -c1-32)
K=$(grep -o "<apikey>[^<]*" "$LOCALAPPDATA/Syncthing/config.xml" | sed 's/<apikey>//')
curl -s -X POST -H "X-API-Key: $K" "http://127.0.0.1:8384/rest/db/scan?folder=mali-g2-sync" -o /dev/null
sh tools/tablet-st-scan.sh > /dev/null 2>&1
for i in $(seq 1 120); do
  s=$($A shell "md5sum /storage/emulated/0/mali-g2-sync/drv/$name.zip 2>/dev/null" | cut -c1-32)
  [ "$s" = "$m" ] && break
  [ $((i % 10)) = 0 ] && sh tools/tablet-st-scan.sh > /dev/null 2>&1
  sleep 5
done
[ "$s" = "$m" ] || { echo "sync timeout"; exit 1; }
$A shell "su -c 'R=/data/local/tmp/mali-g2; rm -rf \$R/drv/$name; mkdir -p \$R/drv/$name && cd \$R/drv/$name && unzip -o -q /storage/emulated/0/mali-g2-sync/drv/$name.zip && md5sum libvulkan_panfrost.so'"
md5sum tools/work/builds/$tag/libvulkan_panfrost.so
