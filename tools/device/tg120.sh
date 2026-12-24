#!/system/bin/sh
# Tiny Glade Demo in DroidDeck: the 120 Hz settings (with DroidDeck's own DD-FG 2x switched on) or the user's own.
# Close the game first, it reads the file when it starts. Run as root.
# usage: sh tg120.sh on | off
cd /data/data/com.droiddeck.launcher/files/linuxfs/root/.local/share/Steam/steamapps/compatdata/2932580/pfx/drive_c/users/steamuser/Saved*/Tiny*/Steam/*/ || exit 1
own=$(stat -c %u:%g settings.ron)
case $1 in
on)
  [ -f settings.ron.g2bak ] || cp -p settings.ron settings.ron.g2bak
  sed -i 's/^\( *resolution_scale: \)[^,]*,/\10.6,/; s/^\( *fps_limit: \)[^,]*,/\160.0,/; s/^\( *dof_enable: \)[^,]*,/\1false,/; s/^\( *vsync_enable: \)[^,]*,/\1true,/' settings.ron
  pidof gamescope > /dev/null && setsid nohup sh /data/local/tmp/mali-g2/memclk.sh > /dev/null 2>&1 < /dev/null &
  ;;
off) [ -f settings.ron.g2bak ] && cp -p settings.ron.g2bak settings.ron ;;
*) echo "usage: sh tg120.sh on | off"; exit 1 ;;
esac
chown $own settings.ron; restorecon settings.ron 2>/dev/null
grep -E "^ *(resolution_scale|fps_limit|dof_enable|vsync_enable):" settings.ron
