#!/system/bin/sh
# seq439: after seq437, k439 (Kirby exp317 with the GPU pinned, and what holds price.att=15 near 47 fps).
# usage: nohup sh seq439.sh > sgtotk/seq439.txt 2>&1 &
R=/data/local/tmp/mali-g2; cd $R
while pgrep -f '^sh (seq434|seq437|chain434|chain436|chain438|chain386|k437|k438)' > /dev/null; do sleep 30; done
grep -q SEQ437_DONE sgtotk/seq437.txt || { echo "seq437 did not finish"; echo SEQ439_DONE; exit 2; }
sh k439.sh > sgtotk/k439.txt 2>&1; tail -3 sgtotk/k439.txt; echo SEQ439_DONE
