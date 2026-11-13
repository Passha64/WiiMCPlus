# WiiMC+

**A media player for the Nintendo Wii: videos, music, internet radio and TV
channels from SD, USB, your PC (SMB, FTP, DLNA) and the web.**

WiiMC+ 1.0.0 is based on WiiMC 3.1.0, which is based on
[WiiMC](https://github.com/dborth/wiimc) by Tantric and rodries and on
WiiMC-SS by Diego A. By Passha64, made with the help of AI.

🇮🇹 [Leggi in italiano](README.it.md) · 🇪🇸 [Leer en español](README.es.md)

## Screenshots

| | |
|:-:|:-:|
| ![Music player: cover, songs, Japanese titles](screenshots/music-player.png) | ![Music list with the playing strip](screenshots/music-list.png) |
| Music player: cover, songs, Japanese titles | Music list with the playing strip |
| ![Internet radio: station logo and song title](screenshots/online-radio.png) | ![Video player](screenshots/video-player.png) |
| Internet radio: station logo and song title | Video player |
| ![Paused video: the strip to resume it](screenshots/video-resume.png) | ![Sources: SD card and network (DLNA)](screenshots/sources.png) |
| Paused video: the strip to resume it | Sources: SD card and network (DLNA) |

*Taken in the Dolphin emulator. Video: Big Buck Bunny, © Blender Foundation, CC BY 3.0.<br>
Album: Meiko Nakahara, Coconuts House (1982); cover art © its respective owners.*

## Download and installation

1. Download `WiiMCPlus-1.0.0.zip` from the
   [Releases](../../releases) page.
2. Copy the `apps` folder to the root of your SD card or USB drive.
3. Start WiiMC+ from the Homebrew Channel.

WiiMC+ lives in `apps/wiimcplus`, so it can stay next to an old WiiMC in
`apps/wiimc`. On its first start it copies your Online Media list and your
`lists` folder from the old WiiMC.

**Channel for the Wii Menu (optional):** `WiiMCPlus-Channel-Installer-1.0.0.zip`
on the Releases page installs a WiiMC+ channel. Copy its `apps` folder to the
SD card and start the installer from the Homebrew Channel. An old WiiMC
channel can stay: it keeps opening the old WiiMC.

## What's in it

**Music**
- A music player with the cover, the queue (playlist) and the time; songs can
  be moved or removed from the queue.
- A small strip with the cover, title and controls while you browse.
- Song titles from the tags, track order, shuffle without repeats, a cover and
  clock screensaver made for CRT TVs.

**Video**
- Previous/next episode, resume points, seeking with the arrows.
- A strip with the paused frame, title and time when you go back to the list.
- Subtitles and audio tracks, aspect correction, "16:9 on a 4:3 TV".

**Network**
- SMB2/SMB3 shares (SMB1 as fallback), FTP, and DLNA/UPnP media servers found
  automatically.
- https sites (Mbed TLS), reconnection after a long pause, smart buffering.

**Internet radio and TV channels**
- "My Lists": put the `.m3u`, `.m3u8` or `.pls` files of radios and TV
  channels in `apps/wiimcplus/lists` and they appear in Online Media.
- HLS live channels, also AES-128 encrypted; one radio on several servers;
  song titles from the stream; buffering and reconnection shown in the strip.
- A list of anime and video game radios is included.

**Everything else**
- Menu in 11 languages: English, Spanish, French, German, Italian,
  Portuguese, Brazilian Portuguese, Russian, Ukrainian, Bulgarian and
  Japanese. Japanese, Chinese, Korean and Cyrillic names are shown (the fonts
  load only when needed).
- Wii Remote, Classic Controller (also Pro) and GameCube controller.
- Settings in sections, with a normal and an advanced mode.

See the [user guide](USER-GUIDE.md) for the controls, radios and TV channels
(also in [Italian](GUIDA-UTENTE.md) and [Spanish](GUIA-USUARIO.md)).

## Notes

- DVD playback is untested. It needs the Hollywood registers open: start
  WiiMC+ from its channel or from its Homebrew Channel entry.
- YouTube links in some lists go through third-party services (for example
  RiiTube), not through WiiMC+: if one stops working, the service is the
  cause.
- The Russian, Ukrainian and Bulgarian translations are new: corrections are
  welcome.
- Problems? Set Settings → Global → Diagnostics to "Logs", repeat what went
  wrong and send `apps/wiimcplus/wiimc_error_log.txt`.

## Support

WiiMC+ is free. If you like it, you can support me or buy me a coffee on
[Patreon](https://www.patreon.com/cw/Passha64). News, questions and bug
reports: [u/Passha64 on Reddit](https://www.reddit.com/user/Passha64/).

## Building

The code builds with devkitPPC and libogc2 in Docker:

```
docker run --rm -v "$PWD":/src -w /src ghcr.io/extremscorner/libogc2@sha256:d575dc7fc373ffcc77248fecf91501117b31650680a985358578cf506ab9af57 make
```

The result is `executables/wiimc.dol` (copy it as `apps/wiimcplus/boot.dol`).

## Licenses

WiiMC+ is free software under the GNU General Public License v3 (`LICENSE`).
It includes MPlayer and FFmpeg (GPL), libsmb2 by Ronnie Sahlberg (LGPL 2.1)
for SMB2/SMB3, Mbed TLS (Apache 2.0) for https, and the fonts Exo 2 and Noto
Sans CJK (SIL Open Font License).

## Update history

[WiiMC+ 1.0.0 - November 2026]

- New name and folder (`apps/wiimcplus`), WiiMC+ channel for the Wii Menu.
- New music player, music strip, paused video strip.
- Internet radio and TV channels: My Lists, HLS channels (also AES-128), radios on
  several servers, song titles, buffering status.
- https with Mbed TLS.
- Russian, Ukrainian and Bulgarian menus; Cyrillic, Japanese, Chinese and
  Korean names.
- Many fixes for crashes and freezes (network, DLNA after a pause, GUI).

[3.1.0 - November 7, 2026] (never released on its own)

- SMB2/SMB3 network shares (libsmb2), with automatic fallback to SMB1 and
  reconnection after a long pause.
- DLNA / UPnP media servers in the source list, with server discovery and
  complete folder listing.
- FTP: passive mode saved correctly; passive mode works behind routers that
  report a wrong address; active mode fixed.
- More reliable FTP, HTTP and network playback.
- Volume control with a real logarithmic scale.
- Video menu: "Video Aspect Correction" and "16:9 Video on 4:3 TV".
- Global settings: "Diagnostics".
- Japanese, Chinese and Korean names and titles.

[3.0.0 - March 30, 2024] WiiMC-SS by Diego A.

[1.3.4 - November 23, 2013] and earlier: WiiMC by Tantric and rodries.
