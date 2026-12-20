#!/system/bin/sh
# PAN_G2_UNIFORM_SELECT: the images of fixtures/fsrun_usel.frag with the option off and on, for every constant file in
# usel/ (u*.bin, random texture words), and the GPU time of one pass. usage: sh usel.sh <tag> [N, default 4]
R=/data/local/tmp/mali-g2; cd $R; L=$R/drv/${1:?tag}/libvulkan_panfrost.so; N=${2:-4}; P=debug.mesa.pan.g2.uniform.select
trap 'setprop $P ""' EXIT; same=0; bad=0; set=
f() { FSRUN_BDA=4096 FSRUN_BDA_FILE=$1 FSRUN_BDA_AT=0 timeout 60 bin/vulkan_fsrun $L usel/usel.spv 1024 1024 8 97 2>&1 | grep -a FSRUN_RESULT | grep -o -E '(frame_us|hash)=[0-9a-fx.]*' | tr '\n' ' '; }
for u in usel/u*.bin; do
  setprop $P ""; a=$(f $u); setprop $P $N; b=$(f $u)
  [ -n "$a" ] && [ "${a##*hash=}" = "${b##*hash=}" ] && same=$((same + 1)) || { bad=$((bad + 1)); echo "$u DIFFERENT"; }
  set="$set ${a##*hash=}"; echo "${u##*/} off $a on $b"
done
echo "USEL $1 N=$N same=$same different=$bad images=$(echo $set | tr ' ' '\n' | sort -u | wc -l)"
