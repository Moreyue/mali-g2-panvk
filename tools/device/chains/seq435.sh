#!/system/bin/sh
# seq435: k435 (Kirby: submissions in flight, CPU time per draw and a pinned GPU, priced on exp313), right after seq432;
# seq433 and seq434 wait for it.
# usage: nohup sh seq435.sh > sgtotk/seq435.txt 2>&1 &
R=/data/local/tmp/mali-g2; cd $R
while pgrep -f '^sh (seq43[12]|chain428|k310)' > /dev/null; do sleep 30; done
grep -q SEQ432_DONE sgtotk/seq432.txt || { echo "seq432 did not finish"; echo SEQ435_DONE; exit 2; }
sh k435.sh > sgtotk/k435.txt 2>&1; tail -3 sgtotk/k435.txt; echo SEQ435_DONE
