#!/bin/sh
# Media of the DVD-copy scenarios (dvd-copie-elenco): a 40 s PAL DVD with
# 4 chapters, as an .iso and as a copied folder, plus an ordinary video.
# Needs ffmpeg, dvdauthor, genisoimage (apt-get install dvdauthor genisoimage).
# Run the scenario with: MEDIA=/srv/prove-dvd python3 tools/test/prova.py dvd-copie-elenco
set -e
OUT=${1:-/srv/prove-dvd}
T=$(mktemp -d)
ffmpeg -loglevel error -y -f lavfi -i "testsrc=size=720x576:rate=25" \
	-f lavfi -i "sine=frequency=440:sample_rate=48000" -t 40 \
	-target pal-dvd -aspect 4:3 "$T/a.mpg"
cat > "$T/d.xml" <<XML
<dvdauthor dest="$T/DVD">
  <vmgm />
  <titleset>
    <titles>
      <video format="pal" aspect="4:3"/>
      <pgc>
        <vob file="$T/a.mpg" chapters="0,0:10,0:20,0:30"/>
      </pgc>
    </titles>
  </titleset>
</dvdauthor>
XML
VIDEO_FORMAT=PAL dvdauthor -x "$T/d.xml" > /dev/null 2>&1
mkdir -p "$OUT/Cartella DVD"
rm -rf "$OUT/Cartella DVD/VIDEO_TS"
cp -r "$T/DVD/VIDEO_TS" "$OUT/Cartella DVD/"
genisoimage -quiet -dvd-video -V FILM_DI_PROVA -o "$OUT/Film di prova.iso" "$T/DVD"
[ -f /srv/prove-media/Video/contatore.mp4 ] && cp /srv/prove-media/Video/contatore.mp4 "$OUT/zz-dopo.mp4"
chmod -R a+rX "$OUT"
rm -rf "$T"
echo "pronto: $OUT"
