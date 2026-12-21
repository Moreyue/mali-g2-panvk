#!/system/bin/sh
# chain407: the frame limit with the driver's interpolation, limit 30 at 120 Hz: exp289 holds the application after
# its present, exp290 before it. SurfaceFlinger's present-to-present histogram for each; system governor.
# usage: sh chain407.sh <unused tag>; needs chain405.sh next to it.
export RUNS="a gov - PANVK_G2_FRAMEGEN=3;PANVK_G2_FPS_LIMIT=30 exp289|b gov - PANVK_G2_FRAMEGEN=3;PANVK_G2_FPS_LIMIT=30 exp290"
exec sh /data/local/tmp/mali-g2/chain405.sh "${1:?tag}" 407
