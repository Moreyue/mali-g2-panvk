# T=<drv tag> S=<first seed> N=<programs a mode> sh fzn.sh <name>...: random programs in every mode
cd /data/local/tmp/mali-g2; mkdir -p sgtotk/fz; O=sgtotk/fz/$T.txt; : > $O
for p in $(getprop | grep -o "debug\.mesa\.[a-z0-9.]*" | sort -u); do setprop $p ""; done
one() { m=$1; k=$2; shift 2; echo "#### $m" >> $O; SYNCFUZZ_SAVE=sgtotk/fz SYNCFUZZ_SHRINK=6 timeout 900 sh fz.sh $T $S $k 60 "$@" >> $O 2>&1; S=$((S+k)); }
one default $((N*2))
one a5i3 $N PANVK_G2_VT_ASYNC=5
one a0i0 $N PANVK_G2_VT_ASYNC=0 PANVK_G2_INV_LAZY=0
one early $N PANVK_G2_IDVS_EARLY=1
one early0 $N PANVK_G2_IDVS_EARLY=1 PANVK_G2_VT_ASYNC=0 PANVK_G2_INV_LAZY=0
one push $N SYNCFUZZ_PUSH=1
one push0 $N SYNCFUZZ_PUSH=1 PANVK_G2_VT_ASYNC=0 PANVK_G2_INV_LAZY=0
one nomerge $N PANVK_G2_PASS_MERGE=0
one more $N SYNCFUZZ_SECONDARY=3 SYNCFUZZ_RESET=1 SYNCFUZZ_REPEAT=1
one more0 $N SYNCFUZZ_SECONDARY=1 SYNCFUZZ_RESET=1 SYNCFUZZ_REPEAT=1 PANVK_G2_VT_ASYNC=0 PANVK_G2_INV_LAZY=0
one repeat-nomerge $N SYNCFUZZ_REPEAT=1 PANVK_G2_PASS_MERGE=0
one depth $N SYNCFUZZ_DEPTH=1 SYNCFUZZ_AREA=1
one depth0 $N SYNCFUZZ_DEPTH=1 PANVK_G2_IDVS_EARLY=1 PANVK_G2_VT_ASYNC=0 PANVK_G2_INV_LAZY=0
one depth-early $N SYNCFUZZ_DEPTH=1 PANVK_G2_IDVS_EARLY=1
one depth-more $N SYNCFUZZ_DEPTH=1 SYNCFUZZ_AREA=1 SYNCFUZZ_SECONDARY=3 SYNCFUZZ_RESET=1 SYNCFUZZ_REPEAT=1
one depth-nomerge $((N/2)) SYNCFUZZ_DEPTH=1 SYNCFUZZ_REPEAT=1 PANVK_G2_PASS_MERGE=0
one track226 $((N/2)) PANVK_G2_VT_TRACK=226
one track0 $((N/2)) PANVK_G2_VT_TRACK=0
one quiet0 $((N/2)) PANVK_G2_QUIET_SKIP=0
one sb0 $((N/2)) PANVK_G2_BARRIER_SB=0
# must go wrong
for e in PANVK_G2_BARRIER_SKIP=8 PANVK_G2_BARRIER_SKIP_PAIRS=2 PANVK_G2_BARRIER_SKIP_PAIRS=4 PANVK_G2_BARRIER_SKIP_PAIRS=64 PANVK_G2_BARRIER_SKIP_PAIRS=128 PANVK_G2_PASS_MERGE=3 PANVK_G2_IDVS_EARLY=6 PANVK_G2_BDA_WIDEN_NEVER=1 "SYNCFUZZ_REPEAT=1 PANVK_G2_PASS_MERGE=0 PANVK_G2_IRD=187"; do
  echo "#### control $e" >> $O; SYNCFUZZ_SHRINK=0 timeout 300 sh fz.sh $T 1 300 60 $e 2>&1 | tail -1 >> $O; done
echo FZN_DONE >> $O
