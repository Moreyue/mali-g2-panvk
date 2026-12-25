# usage (in WSL): bash tools/cttry.sh [--pre-clper] <label> <changed file relative to the repo>...: copy the files into the WSL clone, rebuild the host
# compiler and replay tool, compile the corpus, compare every binary and stats line with /root/ct-base
# The corpus is /root/corpus/<set>/*.nir (copy NIR dumps there); the baseline is a first run: bash tools/ctdump.sh /root/ct-base <replay binary>.
set -e
reader=replay_nir
options=()
if [ "${1:-}" = --pre-clper ]; then
    options+=(--pre-clper)
    reader=replay_nir_pre_clper
    shift
fi
: "${1:?missing output label}"
cd /root/mali-g2-project; L=$1; shift
W=$(cd "$(dirname "$0")/.." && pwd) # the Windows tree, when run as bash /mnt/c/.../tools/cttry.sh
for f in "$@"; do cp "$W/$f" "$f"; done
ninja -C driver/build-host > /tmp/nh.log 2>&1 || { grep -E "error|Error" /tmp/nh.log | head; exit 1; }
python3 tools/build_helpers.py "${options[@]}" > /tmp/bh.log 2>&1 || { tail -5 /tmp/bh.log; exit 1; }
cp "tools/build/bin/$reader" /root/replay_$L
bash "$W/tools/ctdump.sh" /root/ct-$L /root/replay_$L
d=0; for f in /root/ct-base/*.bin; do cmp -s $f /root/ct-$L/$(basename $f) || { d=$((d+1)); [ $d -le 5 ] && echo "differs: $(basename $f)"; }; done
t=0; for f in /root/ct-base/*.txt; do [ $(basename $f) = times.txt ] && continue; cmp -s $f /root/ct-$L/$(basename $f) || t=$((t+1)); done
echo "binaries differing: $d of $(ls /root/ct-base/*.bin | wc -l); stats lines differing: $t"
join -2 3 -1 3 <(sort -k3 /root/ct-base/times.txt) <(sort -k3 /root/ct-$L/times.txt) | sort -k2 -rn | head -12 | awk '{printf "%-40s %6d -> %6d ms\n", $1, $2, $4}'
