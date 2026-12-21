#!/system/bin/sh
# chain417: does the occupancy of vertex shaders limit the position shading at 监视堡? exp298 (TOTKDroid default
# VT_TRACK 226) default and PANVK_G2_VS_REGS_MIN=64 (every vertex shader declares 64 registers, so half as many vertex
# warps fit) in turns, two rounds, GPU 1593.6 MHz, DDR 5472, counters (PRIMASSY_POS_SHADER_WAIT, ITER_TILER_ACTIVE,
# EXEC_CORE_OCCUPANCY_*). If halving hurts, a 16-register tier (what the system driver gives most vertex shaders)
# may help. Then chain415 (render thread CPU, exp293 against exp295). usage: sh chain417.sh
R=/data/local/tmp/mali-g2; cd $R
DDR=5472000000 sh chain386.sh "exp298:2 exp298:2:g2.vs.regs.min=64" base 2 - 1593600000 | sed 's/CHAIN386_DONE/regs done/'
rm -rf $R/sgtotk/c417; cp -r $R/sgtotk/c386 $R/sgtotk/c417; rm -f $R/sgtotk/c417/*.png
sh chain415.sh | sed 's/CHAIN415_DONE/profiles done/'
echo CHAIN417_DONE
