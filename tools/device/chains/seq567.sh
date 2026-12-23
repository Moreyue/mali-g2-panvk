#!/system/bin/sh
# What is left to gain from keeping render passes together, Kirby standing, GPU at 1593.6 MHz, with counters (kc2.py/kcnt.py):
# the installed driver as it is against the G-buffer passes without colour loads and stores (price.att=21, wrong picture),
# and colour targets with storage use compressed (afbc.storage=1, price only). usage: sh seq567.sh > sgtotk/seq567.txt
R=/data/local/tmp/mali-g2; G=/sys/class/devfreq/gpufreq_core; cd $R
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo busy; echo SEQ567_DONE; exit 3; fi
lo=$(tr ' ' '\n' < $G/available_frequencies | grep . | sort -n | head -1); hi=$(tr ' ' '\n' < $G/available_frequencies | grep . | sort -n | tail -1)
free() { pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq; }
fin() { free; for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done; timeout 20 am force-stop com.miHoYo.Yuanshen.nightly; echo SEQ567_DONE; }
trap fin EXIT; trap 'exit 4' INT TERM HUP
pin() { sh pinfreq.sh 1593600000 170 > /dev/null 2>&1 & sh krun.sh "$@"; free; sleep 8; }
pin s567-d1; pin s567-p1 g2.price.att=21; pin s567-a1 g2.afbc.storage=1; pin s567-p2 g2.price.att=21; pin s567-d2
