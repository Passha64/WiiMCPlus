#!/bin/sh
# Makes the small test library that every test server shares (server.sh),
# with ffmpeg. Run once per session; files already there are kept.
#   sh tools/test/make_media.sh [folder]     (default /srv/prove-media)
# Contents:
#   Video/contatore.mp4   20 s, 320x240 H.264 + AAC, a big counter of seconds
#   Video/contatore.avi   the same in MPEG-4 part 2 + MP3 (what most Wii users have)
#   Video/zz-lungo.mp4    5 minutes at 3 Mbit/s: bigger than the cache
#   zz-lingue/due-lingue.mkv  20 s, 16:9, two audio tracks (ita 440 Hz, eng 880 Hz) and a subtitle (ita)
#   zz-lingue/zz-bande.mkv    20 s, 422x320 (a bit narrower than 4:3): bands of ~3 points at the sides
#   zz-lingue/otto-lingue.mkv 20 s, eight audio tracks (ita jpn eng fre ger spa kor chi): the column that scrolls
#   Musica/tono-440.mp3   30 s, 440 Hz, with title and artist
#   Musica/tono-880.mp3   30 s, 880 Hz
#   Musica/zz-lungo.wav   5 min of WAV: the cache holds 47 s of it
#   Musica/lista.m3u      the two tracks
#   copertina.jpg         the logo of the radios of dati/radio-logo.m3u (tvg-logo): the cover on the right, the logo in the strip
#   radio.m3u             a "web radio" pointing at the web server's MP3
#   vivo-radio.m3u        the live radio of radio_live.py (server.sh accendi radio)
set -e
M=${1:-/srv/prove-media}
mkdir -p "$M/Video" "$M/Musica"
F="ffmpeg -loglevel error -y"
counter="drawtext=text='%{eif\:t\:d}':fontsize=120:fontcolor=white:x=(w-tw)/2:y=(h-th)/2"
[ -f "$M/Video/contatore.mp4" ] || $F -f lavfi -i "color=c=0x203060:s=320x240:r=25:d=20" \
	-f lavfi -i "sine=frequency=440:duration=20" -vf "$counter" \
	-c:v libx264 -profile:v main -level 3.0 -pix_fmt yuv420p -c:a aac -b:a 96k "$M/Video/contatore.mp4"
[ -f "$M/Video/contatore.avi" ] || $F -f lavfi -i "color=c=0x602030:s=320x240:r=25:d=20" \
	-f lavfi -i "sine=frequency=660:duration=20" -vf "$counter" \
	-c:v mpeg4 -q:v 5 -c:a libmp3lame -b:a 128k "$M/Video/contatore.avi"
# a long video at a high bit rate (5 minutes, about 3 Mbit/s with noise):
# the cache cannot hold it, so a connection lost in the middle is noticed
# while it plays (video-web-* scenarios: network, internet, server lost)
[ -f "$M/Video/zz-lungo.mp4" ] || $F -f lavfi -i "testsrc2=s=320x240:r=25:d=300" \
	-f lavfi -i "sine=frequency=330:duration=300" -vf "noise=alls=30:allf=t,$counter" \
	-c:v libx264 -preset ultrafast -b:v 3M -maxrate 3M -bufsize 1M -pix_fmt yuv420p -c:a aac -b:a 96k -movflags +faststart "$M/Video/zz-lungo.mp4"
# two audio tracks (audio-tracce, 24/11): Down goes ita -> eng -> ita, never
# "no sound"; one subtitle (ita) for the panel "Audio and subtitles"; 16:9
# (426x240) so the Format button shows bands, fill and stretch on a 4:3 TV.
# In its own folder: the rows of Video stay as the scenarios know
mkdir -p "$M/zz-lingue"
if [ ! -f "$M/zz-lingue/due-lingue.mkv" ] || ! ffprobe -v error -show_entries stream=codec_type -of csv=p=0 "$M/zz-lingue/due-lingue.mkv" | grep -q subtitle; then
	printf '1\n00:00:00,000 --> 00:00:20,000\nSOTTOTITOLO DI PROVA\n' > "$M/zz-lingue/.sub.srt"
	$F -f lavfi -i "color=c=0x206040:s=426x240:r=25:d=20" \
		-f lavfi -i "sine=frequency=440:duration=20" -f lavfi -i "sine=frequency=880:duration=20" -i "$M/zz-lingue/.sub.srt" -vf "$counter" \
		-map 0:v -map 1:a -map 2:a -map 3:s -c:v libx264 -profile:v main -level 3.0 -pix_fmt yuv420p -c:a aac -b:a 96k -c:s srt \
		-metadata:s:a:0 language=ita -metadata:s:a:1 language=eng -metadata:s:s:0 language=ita "$M/zz-lingue/due-lingue.mkv"
	rm -f "$M/zz-lingue/.sub.srt"
fi
# eight languages: more than the 4 rows of the panel (24/11); after
# due-lingue in the folder, so that one stays the first row
if [ ! -f "$M/zz-lingue/otto-lingue.mkv" ]; then
	in=""; map="-map 0:v"; meta=""; i=1
	for l in ita jpn eng fre ger spa kor chi; do
		in="$in -f lavfi -i sine=frequency=$((300 + i * 60)):duration=20"
		map="$map -map $i:a"
		meta="$meta -metadata:s:a:$((i - 1)) language=$l"
		i=$((i + 1))
	done
	$F -f lavfi -i "color=c=0x402060:s=426x240:r=25:d=20" $in -vf "$counter" \
		$map -c:v libx264 -profile:v main -level 3.0 -pix_fmt yuv420p -c:a aac -b:a 64k $meta "$M/zz-lingue/otto-lingue.mkv"
fi
# a long song (5 minutes of WAV, 1411 kbit/s, 53 MB): the 8 MB cache holds
# 47 s of it, so a connection lost in the middle is noticed while it plays
# (musica-rete-*); an MP3 would play on from the cache for minutes
rm -f "$M/Musica/zz-lungo.mp3"
[ -f "$M/Musica/zz-lungo.wav" ] || $F -f lavfi -i "sine=frequency=520:duration=300" \
	-ac 2 -ar 44100 -c:a pcm_s16le "$M/Musica/zz-lungo.wav"
# the live radio's second sound (radio_live.py "stereo"): stereo where the
# station is mono, as the decoder saw it after damaged data (user's log 19/11,
# the sound came back too fast). Outside the shared folder: not in the lists
mkdir -p /srv/prove-extra
[ -f /srv/prove-extra/tono-stereo.mp3 ] || $F -f lavfi -i "sine=frequency=330:duration=30" \
	-ac 2 -ar 44100 -c:a libmp3lame -b:a 128k /srv/prove-extra/tono-stereo.mp3
# a YouTube video as RiiTube sends it (riitube_finto.py): progressive MP4
# (the index at the start, as YouTube's format 18), 640x360 H.264 + AAC,
# 2 minutes at about 400 kbit/s (6 MB: the whole of it fits in the cache)
[ -f /srv/prove-extra/riitube.mp4 ] || $F -f lavfi -i "color=c=0x502060:s=640x360:r=25:d=120" \
	-f lavfi -i "sine=frequency=500:duration=120" -vf "$counter" \
	-c:v libx264 -profile:v main -level 3.0 -b:v 350k -maxrate 400k -bufsize 800k -g 50 -pix_fmt yuv420p \
	-c:a aac -b:a 64k -movflags +faststart /srv/prove-extra/riitube.mp4
# the same as RiiTube's Dailymotion sends it (MPEG-TS: HLS pieces joined by
# yt-dlp) and as its IPTV does (ffmpeg's live fragmented MP4, "ismv")
[ -f /srv/prove-extra/riitube.ts ] || $F -i /srv/prove-extra/riitube.mp4 -c copy -f mpegts /srv/prove-extra/riitube.ts
[ -f /srv/prove-extra/riitube.ismv ] || $F -i /srv/prove-extra/riitube.mp4 -c copy \
	-movflags frag_keyframe+empty_moov -f ismv /srv/prove-extra/riitube.ismv
# fragmented MP4 as today's ffmpeg writes it (ISO "iso5", default-base-is-moof,
# video and audio in each fragment): a RiiTube video came so (28/11) and the
# old reader took the audio from inside the video
[ -f /srv/prove-extra/riitube-iso5.mp4 ] || $F -i /srv/prove-extra/riitube.mp4 -c copy \
	-movflags frag_keyframe+empty_moov+default_base_moof /srv/prove-extra/riitube-iso5.mp4
# a TV channel (HLS: a list of 4 s pieces) made from the long video, served
# by the web server at /extra/hls/ (outside the shared folder: the lists of
# the other scenarios stay as they are). tv-rete-persa
mkdir -p /srv/prove-extra/hls
[ -f /srv/prove-extra/hls/index.m3u8 ] || $F -i "$M/Video/zz-lungo.mp4" -c copy -f hls -hls_time 4 \
	-hls_playlist_type vod -hls_segment_filename /srv/prove-extra/hls/pezzo%03d.ts /srv/prove-extra/hls/index.m3u8
# like the user's "Golden Boy 03" (HandBrake, Nov 2026): 628 pixels wide, not a
# multiple of 8 or 16, MPEG-4 part 2 in MP4, shown 4:3. A white frame on the
# four edges: no black bar may appear beside it and it must be centred (fix374).
# "zz-" so that it comes after the other videos in the list (the scenarios
# count rows)
[ -f "$M/Video/zz-larghezza-628.mp4" ] || $F -f lavfi -i "color=c=0x304030:s=628x480:r=30000/1001:d=20" \
	-f lavfi -i "sine=frequency=550:duration=20" \
	-vf "drawbox=x=0:y=0:w=iw:h=ih:color=white:t=6,$counter,setsar=160/157" \
	-c:v mpeg4 -q:v 4 -c:a aac -b:a 96k "$M/Video/zz-larghezza-628.mp4"
# the same 640 wide (a multiple of 8): the comparison
[ -f "$M/Video/zz-larghezza-640.mp4" ] || $F -f lavfi -i "color=c=0x304030:s=640x480:r=30000/1001:d=20" \
	-f lavfi -i "sine=frequency=550:duration=20" \
	-vf "drawbox=x=0:y=0:w=iw:h=ih:color=white:t=6,$counter" \
	-c:v mpeg4 -q:v 4 -c:a aac -b:a 96k "$M/Video/zz-larghezza-640.mp4"
# six station logos of different sizes, like the user's "Anime and game
# radio" list (a 270 pixel PNG, small square ones, a wide one): the big
# picture of the list changes while the pointer goes over the rows (radio-loghi)
mkdir -p "$M/.loghi"
i=0
for spec in 270x270:0xc04080 145x145:0x40a0c0 300x200:0xe0a020 120x120:0x30c060 200x200:0x8050d0 256x144:0xd04030; do
	i=$((i+1)); sz=${spec%%:*}; col=${spec#*:}
	[ -f "$M/.loghi/logo$i.png" ] || $F -f lavfi -i "color=c=$col:s=$sz:d=1" \
		-vf "drawtext=text='R$i':fontsize=48:fontcolor=white:x=(w-tw)/2:y=(h-th)/2" -frames:v 1 "$M/.loghi/logo$i.png"
done
for hz in 440 880; do
	[ -f "$M/Musica/tono-$hz.mp3" ] || $F -f lavfi -i "sine=frequency=$hz:duration=30" \
		-metadata title="Tono $hz Hz" -metadata artist="Prove WiiMC" -metadata album="Prove" \
		-c:a libmp3lame -b:a 128k "$M/Musica/tono-$hz.mp3"
done
printf '#EXTM3U\n#EXTINF:30,Tono 440 Hz\ntono-440.mp3\n#EXTINF:30,Tono 880 Hz\ntono-880.mp3\n' > "$M/Musica/lista.m3u"
H=$(hostname -I | awk '{print $1}')
# slight bands at the sides on a 4:3 screen (25/11: with the 2% rule the
# Format had only "Original" for such a video)
[ -f "$M/zz-lingue/zz-bande.mkv" ] || $F -f lavfi -i "color=c=0x30a060:s=422x320:r=25:d=20" -f lavfi -i "sine=frequency=500:duration=20" -vf "$counter" \
	-c:v libx264 -profile:v main -level 3.0 -pix_fmt yuv420p -c:a aac -b:a 64k "$M/zz-lingue/zz-bande.mkv"

# the logo of the test radios (it was put there by hand once and got lost:
# the cover tests had nothing to show, 24/11)
[ -f "$M/copertina.jpg" ] || $F -f lavfi -i "color=c=0xd04060:s=300x300:d=1" -vf "drawbox=x=60:y=60:w=180:h=180:color=0xffe060:t=fill" -frames:v 1 "$M/copertina.jpg"
printf '#EXTM3U\n#EXTINF:-1,Radio di prova\nhttp://%s:8080/Musica/tono-440.mp3\n' "$H" > "$M/radio.m3u"
printf '#EXTM3U\n#EXTINF:-1,Radio dal vivo\nhttp://%s:8090/live\n' "$H" > "$M/vivo-radio.m3u" # radio_live.py
ls -R "$M"
