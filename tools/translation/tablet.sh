#!/system/bin/sh
# Run as the DroidDeck app user from the extracted probe directory.
set -eu
if [ "$(id -u)" -eq 0 ]; then
    echo "Run the probe as the unprivileged DroidDeck user" >&2
    exit 2
fi
driver=${1:?path to the Linux driver}
out=${2:?new result directory}
fs=${LINUXFS:-/data/data/com.droiddeck.launcher/files/linuxfs}
lib=$fs/usr/lib/aarch64-linux-gnu
unset LD_PRELOAD
umask 077
export PYTHONHOME="$fs/usr" HOME="$PWD" TMPDIR="$PWD"
set --
if [ "${DX_GCM_AB:-0}" = 1 ]; then
    set -- --dx-gcm-ab
    WORKLOAD=${WORKLOAD:-shared}
fi
exec "$lib/ld-linux-aarch64.so.1" --library-path "$lib" "$fs/usr/bin/python3" -B -s -P \
    ./measure.py linux-arm64 "$out" --linuxfs "$fs" --driver "$driver" --uav \
    --workload "${WORKLOAD:-both}" --samples "${SAMPLES:-31}" "$@"
