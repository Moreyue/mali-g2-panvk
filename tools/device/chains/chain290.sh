#!/system/bin/sh
# chain290: vendor TOTK capture through vsnapdrv again (chain226 / chain271 recipe), this time for the
# vendor's shader code. The executable mappings (gpu_va 0x8000_xxxx_xxxx, 213 maps, ~1.5 MB in chain226)
# are written once and not reused, so unlike the per-frame descriptors they can be trusted. The dumps
# stay on the tablet (~1.3 GB) until the shader program descriptors the rings point at have been looked
# up; delete vsnap290/s0-map-*.bin afterwards.
# usage: sh chain290.sh
R=/data/local/tmp/mali-g2; P=com.totkrecompandroid
S=/data/data/$P/files/vsnap; O=$R/vsnap290
cd $R
faults() { dmesg | grep -v wlan | grep -i -c -E 'page fault|device lost|gpu reset|CS FATAL'; }
restore() { timeout 30 am force-stop $P; rm -rf $S; echo "dmesg $(faults)"; echo CHAIN290_DONE; }
trap restore EXIT
trap 'exit 4' INT TERM HUP
if pidof io.github.freefrank.lostodyssey $P > /dev/null; then echo "game running"; exit 3; fi
f0=$(faults); echo "faults before $f0"
rm -rf $S $O; mkdir -p $O
sh $R/totkbench.sh vsnap 60 400 > $O/bench.out 2>&1 &
n=0; while [ ! -e $S/s0-done ] && [ $n -lt 300 ]; do sleep 2; n=$((n+2)); done
echo "snapshot after $((70 + n)) s: rings $(ls $S/s0-rings-done 2>&1) all $(ls $S/s0-done 2>&1)"
timeout 30 am force-stop $P; wait
tail -2 $O/bench.out
logcat -d -s vsnapdrv | grep "snapshot" | tail -3
mv $S/* $O/ 2>/dev/null; rmdir $S
specs=$(grep -o '"start":"0x[0-9a-f]*","end":"0x[0-9a-f]*"' $O/s0-maps.jsonl | sed 's/"start":"0x\([0-9a-f]*\)","end":"0x\([0-9a-f]*\)"/\1 \2/' |
  while read a b; do [ $((0x$b - 0x$a)) -eq $((0x11000)) ] && echo "$a"; done)
echo "rings: $(echo $specs | wc -w)"
for a in $specs; do
  CSDECODE_NO_SRT=1 timeout 120 $R/bin/csdecode $O s0 $a:10000:r$a > $O/ring-$a.txt 2> $O/ring-$a.err
  rc=$?
  c=$(grep -o 'RUN_IDVS2\|RUN_FRAGMENT2\|RUN_COMPUTE\|SHARED_SB_DEC\|SHARED_SB_INC' $O/ring-$a.txt | sort | uniq -c | tr '\n' ' ')
  echo "ring $a rc $rc lines $(wc -l < $O/ring-$a.txt): $c"
  gzip -f $O/ring-$a.txt; gzip -f $O/ring-$a.err
done
mkdir -p $O/exec; grep -o '"index":[0-9]*,"start":"0x[0-9a-f]*","end":"0x[0-9a-f]*","offset":"0x8000[0-9a-f]*"' $O/s0-maps.jsonl | sed 's/"index":\([0-9]*\),.*"offset":"0x\([0-9a-f]*\)"/\1 \2/' |
  while read i va; do cp $O/s0-map-$i.bin $O/exec/$va.bin; done
echo "exec maps $(ls $O/exec | wc -l) $(du -sk $O/exec | cut -f1) KB"
du -sk $O
