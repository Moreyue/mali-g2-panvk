#!/system/bin/sh
# chain421: exp300 in TOTK: default (ASTC 8x8 and other non-4x4 compressed textures U-interleaved, e.g. the 121-layer
# 1024x1024 ASTC 8x8 array that was LINEAR) against PANVK_G2_TILED_BLOCKS=0 (the old LINEAR), in turns, two rounds,
# 监视堡 and 卡卡利科村, GPU 1593.6 MHz, DDR 5472, counters and screenshots. Rates in sgtotk/c421 (PNGs kept in
# sgtotk/c386 for the comparison, then deleted by hand). usage: sh chain421.sh
R=/data/local/tmp/mali-g2; cd $R
DDR=5472000000 sh chain386.sh "exp300:2 exp300:2:g2.tiled.blocks=0" "base kakariko" 2 - 1593600000 | sed 's/CHAIN386_DONE/totk done/'
rm -rf $R/sgtotk/c421; cp -r $R/sgtotk/c386 $R/sgtotk/c421; rm -f $R/sgtotk/c421/*.png
echo CHAIN421_DONE
