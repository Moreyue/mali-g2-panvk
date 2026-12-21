#!/system/bin/sh
# chain406: chain405's script with other runs, system governor. a: the overlay alone (no frame generation, so the
# overlay's own submission per frame) with anisotropic filtering 16; b: the driver's interpolation with the detailed
# overlay at the bottom right, a limit of 30 frames a second and 144 Hz asked for, with 3 s of screen recording.
# usage: sh chain406.sh <tag from exp289 on>; needs chain405.sh next to it.
export REC=b:94 RUNS="a gov 100,104 PANVK_G2_FRAMEGEN=0;PANVK_G2_HUD=1;PANVK_G2_ANISO=16|b gov 100,102,104 PANVK_G2_FRAMEGEN=3;PANVK_G2_HUD=2;PANVK_G2_HUD_POS=3;PANVK_G2_FPS_LIMIT=30;PANVK_G2_REFRESH=144"
exec sh /data/local/tmp/mali-g2/chain405.sh "${1:?tag}" 406
