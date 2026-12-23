#!/system/bin/sh
# GPU time of every render pass of TOTK in the world (PANVK_G2_PASS_PROF), for tools/analysis/pprof.py: one run, GPU 1593.6 MHz, DDR 5472 or $DDR.
# usage: sh totkpass.sh <label> <driver tag> [place] [prop=value...]   -> sgtotk/<label>-ev.log.gz, the frame rate and the clocks on stdout
R=/data/local/tmp/mali-g2; E=/storage/emulated/0/Android/data/com.totkrecompandroid/files; EV=/storage/emulated/0/Download/panvk-g2-driver-events.log; cd $R
l=${1:?label}; tag=${2:?tag}; pl=${3:-base}; shift 2; [ $# -gt 0 ] && shift
if pidof io.github.freefrank.lostodyssey com.totkrecompandroid com.miHoYo.Yuanshen.nightly > /dev/null; then echo busy; echo TOTKPASS_DONE; exit 3; fi
G=/sys/class/devfreq/gpufreq_core; DD=/sys/class/devfreq/ddr_devfreq; lo=$(cat $G/min_freq); hi=$(cat $G/max_freq); T0=$(cut -d. -f1 /proc/uptime)
fin() { pkill -f pinfreq.sh; echo $hi > $G/max_freq; echo $lo > $G/min_freq; echo 9600000000 > $DD/max_freq; echo 836000000 > $DD/min_freq
  timeout 30 am force-stop com.totkrecompandroid; for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done; rm -f $E/bench.ini $EV
  echo "dmesg $(dmesg | grep -iE 'gpu reset|CS FATAL|device lost' | awk -F'[][]' -v t=$T0 '$2+0 > t {n++} END {print n+0}')"; echo TOTKPASS_DONE; }
trap fin EXIT; trap 'exit 4' INT TERM HUP
: > $EV; chmod 666 $EV
for kv in g2.framegen=0 g2.diagnostics=1 g2.pass.prof=1 g2.trace.after.s=100000 "$@"; do setprop debug.mesa.panvk.${kv%%=*} ${kv#*=}; done
sed 's/^frame_rate = .*/frame_rate = unlocked/' $E/totkrecompandroid.ini > $E/bench.ini; chown $(stat -c %u:%g $E/totkrecompandroid.ini) $E/bench.ini; chmod 660 $E/bench.ini
cp $R/totk-save-out/$pl.sav $E/save-out-$pl/save_0/slot_00/progress.sav
export GPU_PAGES=1441792 WARM=110 SAMP=25 SHOTS=" " DDR=${DDR:-5472000000}
sh $R/totkworld.sh 1593600000 $l $tag $R/sgtotk/$l LARECOMP_SAVE_DIR=save-out-$pl,LARECOMP_SETTINGS=bench.ini,LARECOMP_UNLOCKED_FPS=120,LARECOMP_CUTSCENE_FPS30=0 2> /dev/null | grep -E 'fps_mean|clk'
# The last dumps only: the ones before are from loading.
awk '/pprof begin/ {n++} {l[NR] = $0; k[NR] = n} END {for (i = 1; i <= NR; i++) if (k[i] > n - 4 && l[i] ~ /pprof/) print l[i]}' $EV | gzip > sgtotk/$l-ev.log.gz; ls -la sgtotk/$l-ev.log.gz
