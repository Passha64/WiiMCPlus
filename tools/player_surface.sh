#!/bin/sh
# Lists what MPlayer (source/mplayer/libmplayerwii.a and FFmpeg) uses from
# WiiMC's own code: the symbols MPlayer needs but does not define, that one
# of our objects in build/ defines. Run it after a build, from the repository
# folder, inside the build container:
#
#   docker run --rm -v "$PWD":/src -w /src ghcr.io/extremscorner/libogc2:latest sh tools/player_surface.sh
#
# The menu-facing part of the list must match source/main/player_events.h; the
# rest are system services (video, network, memory, devices). See
# docs/ARCHITECTURE.md, "What MPlayer calls in WiiMC".
set -e
export LC_ALL=C
NM="${DEVKITPPC:-/opt/devkitpro/devkitPPC}/bin/powerpc-eabi-nm"
TMP="${TMPDIR:-/tmp}/player_surface.$$"
mkdir -p "$TMP"
trap 'rm -rf "$TMP"' EXIT

[ -f source/mplayer/libmplayerwii.a ] && [ -d build ] || { echo "build first (no build/ or libmplayerwii.a)"; exit 1; }

"$NM" -u source/mplayer/libmplayerwii.a source/mplayer/ffmpeg/*/*.a 2>/dev/null \
	| awk '{print $2}' | sort -u > "$TMP/needed"
for o in build/*.o; do
	"$NM" --defined-only "$o" 2>/dev/null | awk -v f="$(basename "$o")" '$2 ~ /[TDBRS]/ {print $3, f}'
done | sort -u > "$TMP/ours"

# symbol  file, grouped by our file
join "$TMP/needed" "$TMP/ours" | sort -k2,2 -k1,1 | awk '{printf "%-24s %s\n", $2, $1}'
