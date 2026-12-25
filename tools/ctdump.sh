# usage (in WSL): bash tools/ctdump.sh <out dir> [replay binary]: compile every corpus shader, keep each binary and its stats line, wall ms per shader in <out dir>/times.txt
B=${2:-/root/mali-g2-project/tools/build/bin/replay_nir}; O=$1; rm -rf $O; mkdir -p $O
export NIR_DEBUG=novalidate BIFROST_MESA_DEBUG=novalidate B O
one() { n=$(basename $(dirname $1))-$(basename $1 .nir); s=$(date +%s%N); $B "$1" $O/$n.bin > $O/$n.txt 2> /dev/null; r=$?; e=$(date +%s%N); echo "$(( (e - s) / 1000000 )) $r $n"; }
export -f one
ls /root/corpus/*/*.nir | xargs -P 6 -I{} bash -c 'one {}' > $O/times.txt
awk '{n++; s+=$1; if ($2) f++} END {printf "shaders %d total %.1f s fail %d\n", n, s/1000, f; exit (!n || f > 0)}' "$O/times.txt"
