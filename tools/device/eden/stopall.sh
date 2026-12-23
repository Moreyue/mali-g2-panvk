#!/system/bin/sh
# Ends every Eden test at once: its scripts, the game, props, the pinned clock and the virtual pad; puts back the config
# lines kb.sh, klong.sh and ecfg.sh changed (eden/config.kb, eden/config.ecfg) and the driver Eden had before the tests (edenback.sh). usage: su -c 'sh stopall.sh'
R=/data/local/tmp/mali-g2; P=com.miHoYo.Yuanshen.nightly; CF=/storage/emulated/0/Android/data/$P/files/config/config.ini; G=/sys/class/devfreq/gpufreq_core; cd $R
# ecfg.sh gets a TERM: it puts the CPU clock limit back once its command is gone.
for n in 1 2 3; do ps -A -o PID,ARGS | grep -E "^ *[0-9]+ sh ([a-z]*[0-9]+|kspeed|kb|klong|krun|edenrun|edenplay|pinfreq|fzn|fz|esoak|kdiag2|kprof|kpgo|capwatch)\.sh" | awk '{print $1}' | while read p; do kill -9 $p; done
  ps -A -o PID,ARGS | grep -E "^ *[0-9]+ sh ecfg\.sh" | awk '{print $1}' | while read p; do kill $p; done; sleep 1; done
sleep 2; ps -A -o PID,ARGS | grep -E "^ *[0-9]+ sh ecfg\.sh" | awk '{print $1}' | while read p; do kill -9 $p; done
timeout 20 am force-stop $P; pkill -9 counter_percore
for p in $(getprop | grep -o 'debug\.mesa\.[a-z0-9.]*' | sort -u); do setprop $p ""; done
# Lets go of every clock limit the tests may have written (klong.sh and pinfreq.sh are killed above and cannot do it): the ends of the GPU's own table,
# and for the CPUs their highest clock, which leaves the system's limit in force (ecfg.sh).
t=$(tr ' ' '\n' < $G/available_frequencies | grep . | sort -n); echo "$t" | tail -1 > $G/max_freq; echo "$t" | head -1 > $G/min_freq
for p in 4 8; do cat /sys/devices/system/cpu/cpufreq/policy$p/cpuinfo_max_freq > /sys/devices/system/cpu/cpufreq/policy$p/scaling_max_freq; done
sh edenpad.sh stop > /dev/null 2>&1; ps -A -o PID,ARGS | grep 'pad\.fifo' | grep -v grep | awk '{print $1}' | while read p; do kill -9 $p; done
for K in eden/config.kb eden/config.ecfg; do [ -s $K ] || continue
  for k in $(diff $K $CF | grep '^+[a-z]' | grep -v driver_path | sed 's/^+//; s/[\\=].*//' | sort -u); do
    a=$(grep "^$k.default=" $K | cut -d= -f2); b=$(grep "^$k=" $K | cut -d= -f2)
    sed -e "s|^$k\\\\default=.*|$k\\\\default=$a|" -e "s|^$k=.*|$k=$b|" $CF > eden/cfg.kb; [ -s eden/cfg.kb ] && cat eden/cfg.kb > $CF; rm -f eden/cfg.kb; echo "put back $k"; done
  diff $K $CF | grep -v driver_path | grep -q '^[-+][a-z]' && echo "$K kept: lines still differ" || rm -f $K; done
sh edenback.sh; grep '^use_asynchronous_gpu_emulation=' $CF; md5sum /data/data/$P/files/gpu_driver/*.so
echo "gpu $(cat $G/min_freq) $(cat $G/max_freq), cpu $(cat /sys/devices/system/cpu/cpufreq/policy*/scaling_max_freq | tr '\n' ' '), props $(getprop | grep -c 'debug.mesa.*\[[^]]'), eden $(pidof $P || echo stopped)"
