#!/system/bin/sh
# chain408: chain405's script on exp292, system governor. a: the frame limit alone (no frame generation, no overlay, so
# the pass-through branch) at 30; b: the overlay with the app's GPU clock lock at 748.8 MHz (gpulock.sh started before
# the game, as the app does), to see the clock held and the system's limits back after the game exits. b's conf has no
# PANVK_G2_FRAMEGEN, so TOTKDroid's default 3 (the driver's interpolation) is on as well.
# usage: sh chain408.sh <tag from exp290 on>; needs chain405.sh and gpulock.sh next to it.
export LOCK=b:748800000 RUNS="a gov - PANVK_G2_FRAMEGEN=0;PANVK_G2_FPS_LIMIT=30|b gov 100 PANVK_G2_HUD=1"
exec sh /data/local/tmp/mali-g2/chain405.sh "${1:?tag}" 408
