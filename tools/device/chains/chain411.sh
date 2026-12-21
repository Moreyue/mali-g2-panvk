#!/system/bin/sh
# chain411: exp293 (PANVK_G2_VT_TRACK 226 by default in TOTKDroid). vulkan_vtdep with 226 (alone, cut, each piece
# submitted on its own; 18 has to fail, else the test cannot tell), then TOTK at 监视堡 and 卡卡利科村 with no
# properties, exp292 and exp293 in turns, system governor, no frame cap, no frame generation, a screenshot at 145 s in
# round 1 for each. usage: sh chain411.sh
R=/data/local/tmp/mali-g2; cd $R
sh chain390.sh exp293 "226 226/1 226/2 18" | sed 's/CHAIN390_DONE/vtdep done/'
sh chain386.sh "exp292:2 exp293:2" "base kakariko" 2 - | sed 's/CHAIN386_DONE/totk done/'
echo CHAIN411_DONE
