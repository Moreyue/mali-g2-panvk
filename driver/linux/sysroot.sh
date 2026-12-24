#!/bin/sh
# Unpack what the Linux build links against into a directory: arm64 packages of Ubuntu 24.04 (glibc 2.39), checked
# with apt against Ubuntu's keyring. Nothing is installed on this machine and no root is needed.
#
# usage: linux/sysroot.sh <directory>
#   <directory>/host gets a wayland-scanner for this machine when it has none.
# Requires: apt-get and dpkg-deb (Debian or Ubuntu), the ubuntu-archive-keyring package.
set -eu

DEST=$(realpath -m "${1:?directory}")
KEYS=/usr/share/keyrings/ubuntu-archive-keyring.gpg
PACKAGES="libc6-dev libstdc++-13-dev linux-libc-dev libdrm-dev libwayland-dev wayland-protocols libx11-xcb-dev
 libxcb-dri3-dev libxcb-present-dev libxcb-randr0-dev libxcb-sync-dev libxcb-xfixes0-dev libxcb-keysyms1-dev
 libxcb-shm0-dev libxshmfence-dev libxrandr-dev libzstd-dev zlib1g-dev libexpat1-dev"

if [ -e "$DEST" ]; then
   echo "error: $DEST exists" >&2
   exit 1
fi
NEW="$DEST.new"
APT="$NEW/.apt"
rm -rf "$NEW"
mkdir -p "$APT/etc/apt/apt.conf.d" "$APT/etc/apt/preferences.d" "$APT/var/lib/apt/lists/partial" \
   "$APT/var/cache/apt/archives/partial" "$APT/var/lib/dpkg"
: > "$APT/var/lib/dpkg/status"
for suite in noble noble-updates noble-security; do
   echo "deb [arch=arm64 signed-by=$KEYS] http://ports.ubuntu.com/ubuntu-ports $suite main universe"
done > "$APT/etc/apt/sources.list"
apt() {
   apt-get -qq -o Dir="$APT" -o Dir::State::status="$APT/var/lib/dpkg/status" -o APT::Architecture=arm64 \
      -o APT::Architectures=arm64 -o Debug::NoLocking=1 "$@"
}
apt update
# shellcheck disable=SC2086
apt install -y --download-only --no-install-recommends $PACKAGES
for deb in "$APT"/var/cache/apt/archives/*.deb; do
   dpkg-deb -x "$deb" "$NEW"
done
rm -rf "$APT"

# The packages count on /lib -> usr/lib, and absolute links must stay inside.
for dir in bin sbin lib; do
   [ -e "$NEW/$dir" ] || ln -s "usr/$dir" "$NEW/$dir"
done
find "$NEW" -type l -lname '/*' | while read -r link; do
   ln -sfn "$(realpath -m --relative-to="$(dirname "$link")" "$NEW$(readlink "$link")")" "$link"
done

if ! command -v wayland-scanner >/dev/null 2>&1; then
   mkdir -p "$NEW/host/deb"
   (cd "$NEW/host/deb" && apt-get -qq download libwayland-bin)
   dpkg-deb -x "$NEW"/host/deb/libwayland-bin*.deb "$NEW/host"
   rm -rf "$NEW/host/deb"
fi
mv "$NEW" "$DEST"
