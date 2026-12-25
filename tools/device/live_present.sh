#!/system/bin/sh
# Run as adb shell. Start live_frames.py sample in the app as soon as 0.sf exists.
set -eu
dir=${1:?new output directory}
layer=${2:?exact SurfaceFlinger layer name including number}
mkdir "$dir"
cd "$dir"
index=0
while [ "$index" -lt 28 ]; do
    dumpsys SurfaceFlinger --latency "$layer" > pending
    if [ "$(wc -l < pending)" -lt 2 ]; then
        echo "Missing history for $layer" >&2
        exit 1
    fi
    echo "$layer" >> list
    mv pending "$index.sf"
    index=$((index+1))
    sleep 0.84
done
