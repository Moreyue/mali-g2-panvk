#!/system/bin/sh
# seq431: chain430 (exp310 checks), then if vtdep and regress are clean the Kirby runs (k310.sh, local script) and TOTK
# (chain428), one after the other, detached. Outputs: sgtotk/c430.txt, sgtotk/krun/k310.txt, sgtotk/c428.txt.
# usage: nohup sh seq431.sh <exp310 zip name> &
R=/data/local/tmp/mali-g2; cd $R; Z=${1:?exp310 zip name}
while pgrep -f '^sh chain429' > /dev/null; do sleep 20; done
sh chain430.sh exp310 > sgtotk/c430.txt 2>&1
bad=$(grep -E '^(def|2274)' sgtotk/c430.txt | grep -v -c 'bad=0 ')
if [ "$bad" != 0 ] || ! grep -q 'regress: 36 pass, 0 fail, faults 0' sgtotk/c430.txt; then echo "c430 not clean ($bad)" >> sgtotk/c430.txt; echo SEQ431_DONE >> sgtotk/c430.txt; exit 5; fi
sh k310.sh $Z > sgtotk/krun/k310.txt 2>&1
grep -q touched sgtotk/krun/k310.txt && { echo SEQ431_DONE >> sgtotk/krun/k310.txt; exit 4; }
sh chain428.sh > sgtotk/c428.txt 2>&1
echo SEQ431_DONE >> sgtotk/c428.txt
