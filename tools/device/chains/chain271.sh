#!/system/bin/sh
# chain271: vendor TOTK capture through vsnapdrv again (chain226 recipe), to read the vendor's
# vertex/tiler ring: whether and where it waits for the fragment queue after TOTK's
# ALL_COMMANDS -> ALL_COMMANDS barriers (2.69 §93). chain226 decoded all 24 rings in one csdecode
# run, which crashed in the third ring; here every ring is decoded on its own (CSDECODE_NO_SRT=1,
# 120 s timeout), compressed, and the mapping dumps are deleted afterwards.
# usage: sh chain271.sh
R=/data/local/tmp/mali-g2; P=com.totkrecompandroid
S=/data/data/$P/files/vsnap; O=$R/vsnap271
cd $R
faults() { dmesg | grep -v wlan | grep -i -c -E 'page fault|device lost|gpu reset|CS FATAL'; }
restore() { timeout 30 am force-stop $P; rm -f $O/s0-map-*.bin; rm -rf $S; echo "dmesg $(faults)"; echo CHAIN271_DONE; }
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
rm -f $O/s0-map-*.bin
du -sk $O
