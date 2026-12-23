#!/system/bin/sh
# Frames shown evenly (PANVK_G2_PACE=1, b) against as they come (a) in other games than Kirby, system governor, Eden's settings as the
# user has them: nothing may get worse where the frames already come evenly, or at half the rate.
# usage: [GAMES='poke lal dogs'] [ORDER='a1 b1 b2 a2'] sh seq533.sh <tag> [cfg.key=value | prop=value ...]     results: sgtotk/seq533.txt, sgtotk/long533*.txt
R=/data/local/tmp/mali-g2; cd $R; O=sgtotk/seq533.txt; : > $O; P=com.miHoYo.Yuanshen.nightly
while ps -A -o ARGS | grep -qE "^sh (seqrep|lfix|ltry|seq532).sh"; do sleep 5; done
t=$1; shift; timeout 20 am force-stop $P; sh edeninst.sh eden/$t.zip $t | grep -E '^[0-9a-f]{32}' >> $O
game() { unset LOADS; case $1 in
  poke) export ROM=pokemon-bd.xci SAVE=0100000011D90000 FIRST="A wait:6 A wait:25 stick:0:1:0.5" LOOP="stick:1:0:1.5 stick:-1:0:1.5";;
  lal) export ROM=live-a-live.nsp SAVE=0100CF801776C000 LOADS=50 LOOP="stick:1:0:2 stick:-1:0:2 wait:2"
    export FIRST="A wait:15 A wait:9 A wait:4 A wait:8 A wait:3 A wait:12 A wait:6 A wait:6 A wait:6 UP wait:1 A wait:34";;
  dogs) export ROM=$(ls /storage/emulated/0/SwitchDroid/rom | grep -i metal | head -1) SAVE=0100A6E01681C000 LOOP="stick:1:0:3 stick:0:1:3 stick:-1:0:3 stick:0:-1:3"
    export FIRST="A wait:4 A wait:4 A wait:25 A wait:2 A wait:2 hold:B:6 A wait:1 A wait:1 A wait:1 A wait:1 A wait:1 A wait:1 A wait:1 A wait:1 wait:4";; esac; }
for g in ${GAMES:-poke lal dogs}; do game $g; for x in ${ORDER:-a1 b1 b2 a2}; do l=long533$g$x; w=0; while [ $(sh touched.sh) -lt 60 ] && [ $w -lt 20 ]; do w=$((w + 1)); sleep 20; done; sleep 10
  case $x in b*) p=g2.pace=1;; *) p=g2.pace=0;; esac
  sh klong.sh $l 2 $p "$@" > sgtotk/$l.txt 2>&1; echo "$(date +%T) $l $p $*" >> $O; grep -E '^(min|dmesg|pace|touched|Eden)|panvk record' sgtotk/$l.txt >> $O; done; done
echo SEQ533_DONE >> $O
