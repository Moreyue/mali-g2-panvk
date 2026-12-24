#!/system/bin/sh
# lx.sh <driver.so> <program> [args]: the glibc driver on the real GPU
D=/data/local/tmp/mali-g2/lrt; so=$1; shift
mkdir -p $D/tmp; echo "{\"file_format_version\":\"1.0.0\",\"ICD\":{\"library_path\":\"$so\",\"api_version\":\"1.4.0\"}}" > $D/tmp/icd.json
unset LD_PRELOAD
export VK_DRIVER_FILES=$D/tmp/icd.json VK_LOADER_LAYERS_DISABLE='~all~' XDG_RUNTIME_DIR=$D/tmp TMPDIR=$D/tmp HOME=$D/tmp
p=$1; shift
exec timeout 60 $D/lib/ld-linux-aarch64.so.1 --library-path $D/lib $D/$p "$@"
