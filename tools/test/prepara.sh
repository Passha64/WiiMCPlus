#!/bin/sh
# Prepares a cloud session for the tests (once per session):
#   sh tools/test/prepara.sh <dolphin AppImage>
# 1. Dolphin extracted to /home/claude/dolphin (the AppImage needs no FUSE then)
# 2. the system libraries Dolphin needs, Xvfb and the test servers' programs
# 3. the test media (make_media.sh)
# Then: build the test version and run the scenarios (README.md).
set -e
APP="$1"
T=$(dirname "$(realpath "$0")")
D=/home/claude/dolphin
[ -n "$APP" ] || [ -x "$D/squashfs-root/usr/bin/dolphin-emu" ] || { echo "uso: prepara.sh <AppImage di Dolphin>"; exit 2; }
if [ ! -x "$D/squashfs-root/usr/bin/dolphin-emu" ]; then
	mkdir -p "$D" && cp "$APP" "$D/dolphin.AppImage" && chmod +x "$D/dolphin.AppImage"
	(cd "$D" && ./dolphin.AppImage --appimage-extract > /dev/null)
fi
apt-get update -qq > /dev/null
apt-get install -y -qq libopengl0 libgl1 libegl1 libgl1-mesa-dri libglx-mesa0 \
	libxkbcommon-x11-0 libxcb-cursor0 libxcb-icccm4 libxcb-keysyms1 libxcb-shape0 \
	libxcb-render-util0 libxcb-image0 libasound2t64 libpulse0 xvfb imagemagick \
	samba minidlna vsftpd > /dev/null
sh "$T/make_media.sh" > /dev/null
echo "pronto: Dolphin in $D, media in /srv/prove-media"
