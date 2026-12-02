# RiiTube with channels, seeking and subtitles

A small server that behaves as RiiTube (riitube.rc24.xyz) for WiiMC, WiiMC+
and WiiMC-SS, and adds the videos of a YouTube channel and going back and
forward in a YouTube video.

```
/wiimc/?q=<words>                 RiiTube's search, with the channels found for
                                  the same words on top of its first page
                                  ("Channel: <name>", at most 2): opened, the
                                  channel's latest videos
/wiimc/?channel=<name>[&page=N]   the channel's videos, newest first, 20 a page
/video/wii/?q=<id>                the YouTube video as an ordinary MP4: its
                                  length and byte ranges (see below)
/subs/wii/?q=<id>[&lang=xx]       the video's subtitles as SRT (see below)
anything else                     asked to the real RiiTube (Most popular,
                                  Trending, Dailymotion, Vimeo)
```

## Subtitles

Every YouTube video of a page (search, channel) gets one more field after its
`URL=`: `subtitle=<server>/subs/wii/?q=<id>`. Players that do not know it
ignore it (WiiMC-SS's PLX reader takes only version, type, name, URL, thumb,
xml, tunein, processor); WiiMC+ adds `&lang=<its subtitle language>` and
loads it as an external subtitle. The server asks yt-dlp for the subtitles
written for the video, else YouTube's automatic ones, in that language, else
English, else the first there is, and turns the WebVTT into SRT (the 2012
MPlayer of WiiMC reads SRT, not WebVTT). The automatic ones say each line
twice (a cue with the words timed one by one, then a 10 ms cue with the two
lines): each line is kept once, from its start to the next one. No subtitles:
404, the video plays without. Tested in WiiMC+ on the bench with a WebVTT
written as YouTube's automatic ones (`RIITUBE_FAKE_SUBS=<file.vtt>`); YouTube
itself asks this datacenter to sign in, so the yt-dlp part is to be tried on
RiiTube's server.

## Seeking

RiiTube pipes yt-dlp's download to the Wii: no length, no ranges, so a
player can only move inside what has arrived. Here yt-dlp only gives the
address of the video's own MP4 (format 18, or another MP4 with sound and
picture in one file); the server then answers the Wii as any web server
does:

- `200`, `Content-Length`, `Accept-Ranges: bytes` for the whole file;
- `206`, `Content-Range` for `Range: bytes=N-` (what MPlayer sends to seek),
  each asked to YouTube with the same range.

Nothing changes in the players: MPlayer's http reader (WiiMC, WiiMC-SS,
WiiMC+) already seeks this way in any web MP4 (checked in WiiMC-SS's
`stream/http.c`, `network.c`: seekable with `Accept-Ranges: bytes`, the length
taken from the `200` answer only, a seek reconnects with `Range: bytes=N-` and
takes `200` or `206`). The address is kept for 3 hours and asked again if
YouTube answers 403. When there is no single MP4 with ranges (a live, a
format in pieces) or anything fails, the video comes from RiiTube as before.
Dailymotion and Vimeo (`&site=`) are not touched.

Test bench without YouTube: `RIITUBE_FAKE_SOURCE=<url of an MP4 on a web
server with ranges>` and `RIITUBE_FAKE_RATE=<bytes a second>` make every
video that file, sent as slowly as YouTube. In WiiMC+ (01/12/2026): a 5-minute
640x360 MP4 at 150 KB/s, a jump to 80% (far past the part downloaded) asked
for byte 22,585,344 on and played at 4:00 in sync; back to 20% asked again
and played at 1:00. On a datacenter YouTube refuses the download without a
PO token (403, yt-dlp too): the real addresses need RiiTube's own setup
(bgutil, proxy, cookies), so this part is to be tried on RiiTube's server.

A channel in the search is a `type=playlist` entry, as RiiTube's own "Next
page": every WiiMC opens it as a list. The search's "Next page" and "New
search" come back to this server.

`<name>` is what the user types: `@MrBeast`, `MrBeast`, `Giorgio Vanni`, a
channel id (`UC...`) or the channel's address. A name without `@` is looked
up among YouTube's channels (the first one found).

The answer is the same PLX as RiiTube's search (`type=video`, `name`, `URL`,
`thumb`, `duration`, then `Previous page` / `Next page` / `New search`), so
every WiiMC that reads RiiTube's search reads it too: nothing changes in the
players. The list comes from the channel's "Videos" page read with yt-dlp
(the same tool RiiTube uses for the videos); no API key, no Invidious.

## Run it

```
pip install "yt-dlp[default]"    # with the solver of YouTube's challenges (needs Deno)
python3 riitube_canali.py 8096 192.168.1.10
```

(`192.168.1.10`: the address of the PC on the home network, for the "Next
page" links.) Then in Online Media (`onlinemedia.xml`):

```xml
<link name="YouTube - Search a channel" type="search" addr="http://192.168.1.10:8096/wiimc/?channel=" />
```

## For RiiTube

The parts to take are `channel_page()` (with `find_channel()`) and, for the
channels in the search, `search_channels()` (`search_page()` shows where they
go: after the page's head, before the first video): it builds the
page from yt-dlp's flat list of `https://www.youtube.com/<channel>/videos`
and needs only `VIDEO_URL` and `THUMB_URL` set to RiiTube's own.

Tried on 01/12/2026 with YouTube's real pages: a channel by name in about
4 s, the next page in about 3 s, a search with its channels in 3-5 s (the
channels are looked for while RiiTube searches); in WiiMC+ (test bench) the list opens as a
search and the video plays from RiiTube. WiiMC-SS: checked on its source
(search entries append the typed text to the address; its PLX reader takes
type, name, URL, thumb).
