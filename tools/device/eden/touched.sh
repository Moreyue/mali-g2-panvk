#!/system/bin/sh
# seconds since someone last touched the screen (the touchscreen's own events, not the scripted pad); 9999 when none is logged
l=$(logcat -d -v epoch -t 60000 | grep 'notifyMotion - ' | grep 'source=0x1002' | tail -1 | awk '{print int($1)}')
[ -n "$l" ] && echo $(($(date +%s) - l)) || echo 9999
