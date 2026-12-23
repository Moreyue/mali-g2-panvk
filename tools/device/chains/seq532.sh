#!/system/bin/sh
# Kirby at the clock limits of a warm tablet: the driver's recording thread off (o) against automatic (r, the default); n (exp404
# or later): automatic, but the application calls the vkCmd* functions without the forwarding in between, and it never starts.
# usage: [ORDER='r1 o1 o2 r2'] sh seq532.sh <tag> [cfg.key=value | prop=value ...]     results: sgtotk/seq532.txt, sgtotk/long532*.txt
R=/data/local/tmp/mali-g2; cd $R; O=sgtotk/seq532.txt; : > $O; P=com.miHoYo.Yuanshen.nightly
while ps -A -o ARGS | grep -qE "^sh (seqrep|lfix|ltry).sh"; do sleep 5; done
t=$1; shift; timeout 20 am force-stop $P; sh edeninst.sh eden/$t.zip $t | grep -E '^[0-9a-f]{32}' >> $O
run() { l=long532$1; shift; w=0; while [ $(sh touched.sh) -lt 60 ] && [ $w -lt 20 ]; do w=$((w + 1)); sleep 20; done; sleep 15
  CAP=1968000 CAP8=2044800 sh ecfg.sh -- sh klong.sh $l 2 cfg.use_asynchronous_gpu_emulation=true cfg.async_presentation=true "$@" > sgtotk/$l.txt 2>&1
  echo "$(date +%T) $l $*" >> $O; grep -E '^(min|dmesg|pace|touched|Eden)|panvk record' sgtotk/$l.txt >> $O; }
for x in ${ORDER:-r1 o1 o2 r2}; do case $x in o*) run $x g2.record.thread=0 "$@";; n*) run $x g2.record.thread=24 "$@";; *) run $x "$@";; esac; done
echo SEQ532_DONE >> $O
