#!/system/bin/sh
# chain415: the render thread's CPU time in the driver, exp293 against exp295 (one reference per object in the
# command queue, descriptor pool layout cache with probing): one profiled round of chain410 each at 监视堡, system
# governor, record thread on. Profiles in sgtotk/c415-<tag>. usage: sh chain415.sh
R=/data/local/tmp/mali-g2; cd $R
for t in exp293 exp295; do
  ONLY=b sh chain410.sh $t | sed "s/CHAIN410_DONE/$t done/"
  rm -rf $R/sgtotk/c415-$t; mv $R/sgtotk/c410 $R/sgtotk/c415-$t
done
echo CHAIN415_DONE
