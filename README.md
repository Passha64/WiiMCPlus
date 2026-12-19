# WiiMC+

**A media player for the Nintendo Wii: videos, music, internet radio and TV
channels from SD, USB, your PC (SMB, FTP, DLNA) and the web.**

WiiMC+ 1.3.1 is based on WiiMC 3.1.0, which is based on
[WiiMC](https://github.com/dborth/wiimc) by Tantric and rodries and on
WiiMC-SS by Diego A. By Passha64, made with the help of AI.

> **Note:** this is a new project. It is not the old "WIIMC+ Enhancement
> Pack" by cadbusca and has nothing to do with it, apart from a similar name.

🇮🇹 [Leggi in italiano](README.it.md) · 🇪🇸 [Leer en español](README.es.md)

## Screenshots

| | |
|:-:|:-:|
| ![Music player: cover, queue, Japanese titles](screenshots/music-player.png) | ![Music list with the playing strip](screenshots/music-list.png) |
| Music player: cover, queue, Japanese titles | Music list with the playing strip |
| ![Video player](screenshots/video-player.png) | ![Paused video: the strip to resume it](screenshots/video-resume.png) |
| Video player | Paused video: the strip to resume it |
| ![Internet radio: station logo, song title, LIVE](screenshots/online-radio.png) | ![Settings in 12 sections, Calibrate the TV](screenshots/settings.png) |
| Internet radio: station logo, song title, LIVE | Settings in 12 sections, Calibrate the TV |
| ![The WiiMC Classic theme](screenshots/classic-theme.png) | ![Choosing a theme](screenshots/themes.png) |
| The WiiMC Classic theme | Choosing a theme |

*Taken in the Dolphin emulator. Video: Big Buck Bunny, © Blender Foundation, CC BY 3.0.<br>
Album: Meiko Nakahara, Coconuts House (1982); cover art © its respective owners.*

## Download and installation

1. Download `WiiMCPlus-1.3.1.zip` from the
   [Releases](../../releases) page.
2. Copy the `apps` folder to the root of your SD card or USB drive. If you
   are updating, merge it with the one already there: your settings and
   lists are kept.
3. Start WiiMC+ from the Homebrew Channel.

WiiMC+ lives in `apps/wiimcplus`, so it can stay next to an old WiiMC in
`apps/wiimc`. On its first start it copies your `lists` folder from the old
WiiMC. Your old Online Media list (`onlinemedia.xml`) is not copied: copy it
into `apps/wiimcplus` yourself if you want it.

**Channel for the Wii Menu (optional):** `WiiMCPlus-Channel-Installer-1.1.0.zip`
on the Releases page installs a WiiMC+ channel. Copy its `apps` folder to the
SD card and start the installer from the Homebrew Channel. The channel starts
WiiMC+ from the SD card, so it works with 1.3.1 too. An old WiiMC channel can
stay: it keeps opening the old WiiMC.

If WiiMC+ doesn't start well after an update, hold **B** while it starts: it
goes back to the default theme and turns off 576p.

## What's in it

**Look**
- Themes: black, white, paper and the WiiMC Classic theme, for 16:9 and
  4:3 / CRT TVs.
- Calibrate the TV: the TV type, where the sound comes from and the screen
  edges in a few steps.
- European videos at 576p (component cable), with a test that goes back by
  itself if the TV doesn't support it.

**Music**
- A music player with the cover, the queue (playlist) and the time; songs can
  be moved or removed from the queue.
- A small strip with the cover, title and controls while you browse.
- Song titles from the tags, track order, shuffle without repeats, a cover and
  clock screensaver made for CRT TVs.
- Queue, shuffle, repeat, music and radio without a break, favourite radios.

**Video**
- DVD video with the disc's own menus (pointer or arrows, buttons lit as the
  disc draws them), its audio and subtitles, previous/next scene and episode.
- Copies of DVDs on any Wii: .iso files and VIDEO_TS folders from SD, USB or
  a network share (SMB), with their menus, as from the disc.
- Previous/next episode, resume points, seeking with the arrows.
- A strip with the paused frame, title and time when you go back to the list.
- Nintendo videos: Mobiclip (.mo) and THP from Wii and GameCube games,
  Flipnotes from the DSi (.ppm) and the 3DS (.kwz), repeating as on the
  console.
- Old formats: RealMedia (.rm, .rmvb), Smacker (.smk), Cinepak, MS Video 1,
  Indeo 3, besides DivX/XviD AVI.
- Subtitles and audio tracks, aspect correction, "16:9 on a 4:3 TV".
- Subtitles: a font for each alphabet, forced subtitles, WebVTT, subtitles
  from DLNA servers.
- RiiTube: videos start sooner, with their length and seeking in the part
  already downloaded.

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
- Settings in 12 sections, with a normal and an advanced mode.

See the [user guide](USER-GUIDE.md) for the controls, radios and TV channels
(also in [Italian](GUIDA-UTENTE.md) and [Spanish](GUIA-USUARIO.md)).

## Notes

- DVD video works on the Wiis whose drive reads video DVDs (the first models)
  and needs the Hollywood registers open: start WiiMC+ from its channel or
  from its Homebrew Channel entry. Copies of DVDs (.iso, VIDEO_TS folders)
  play on every Wii, from SD, USB or SMB. A copy that is still
  copy-protected (encrypted) may not play: the copy must be decrypted.
- YouTube links in some lists go through third-party services (for example
  RiiTube), not through WiiMC+: if one stops working, the service is the
  cause.
- The Russian, Ukrainian and Bulgarian translations are new: corrections are
  welcome.
- USB network adapter together with a hard disk powered only by USB: not
  supported when both are plugged in at start-up. The Wii's USB ports cannot
  power both: black screen after the channel's "Loading", or network and disk
  that do not work. Plug the hard disk in after WiiMC+ has started (it is
  found within a few seconds), or power it from a powered USB hub or its own
  power supply (then there is no limit). USB sticks use little power and are
  fine. Wi-Fi works too, but the Wii's Wi-Fi is weak: the cable is much
  steadier for videos.
- Problems? Set Settings → General → Diagnostics to "Logs", repeat what went
  wrong and send `apps/wiimcplus/wiimc_error_log.txt`.
  If WiiMC+ stays black while starting, send `boot_log_prev.txt` from the
  same folder too: it shows where the start stopped.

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
Sans CJK (SIL Open Font License). The Mobiclip and Flipnote decoders come from
[wii-mobiclip-player](https://github.com/quatric/wii-mobiclip-player) by
quatric (MIT).

## Update history

[WiiMC+ 1.3.1 - December 19, 2026]

- Old video formats: RealMedia (.rm, .rmvb: RealVideo 1-4, Cook, RealAudio
  14.4/28.8), Smacker (.smk) from PC games, Cinepak, Microsoft Video 1 and
  Indeo 3, the videos of the 90s and of old CD-ROMs. The RealVideo decoders
  take their memory only when such a file is opened.

[WiiMC+ 1.3.0 - December 19, 2026]

- Copies of DVDs on any Wii, no DVD drive needed: an .iso file or a folder
  with VIDEO_TS from SD, USB or SMB shows in the list as one video, named as
  the file or the folder, and plays with the disc's menus, audio and
  subtitles. Read ahead like the disc, so they play smoothly from a network
  share too. The DVD button at the top stays for the disc in the drive.
- The disc's menus are shown by default (Settings → DVD → DVD Menu: Show),
  also after an update from an older version.
- DVD menus smoother: the layer of the buttons is drawn only where it shows
  something; moving menus keep their music.
- DVD still pictures (warnings, menus that do not move) last as long as on a
  DVD player, and the bar's time goes on during them.
- Subtitles turned off in a disc's menu stay off, also when the disc asks for
  a subtitle track the film does not have.
- DVD video, on the Wiis whose drive reads video DVDs: the disc's own menus
  with the pointer or the arrows, the chosen button lit in the disc's own
  style; A or the pointer to choose, 2 (L) to go back to the disc menu.
- The audio and the subtitles chosen in the disc's menu are kept for the
  film; forced subtitles (signs, foreign dialogue) come by themselves in the
  audio's language; the subtitle tracks say what they are (large, for
  children, for the deaf, commentary).
- DVD subtitles drawn over the video, sharp, at the size of the subtitle
  settings, kept on the screen.
- Previous and next in the bar go to the scene before and after (back within
  3 seconds: the scene before, otherwise the start of the scene); from the
  last scene, the next episode.
- Smooth playback: the drive reads ahead, the film goes on from one part of
  the disc to the next without stops, sound and picture start together;
  seeking uses the disc's own time map.
- The disc's name as the title; the wait window says when it reads the
  disc's keys; more discs whose keys could not be read now play.
- Discs with data: very large folders are refused instead of being read
  for minutes.
- Web videos: a server that answers and sends nothing stops the video with
  a message.

[WiiMC+ 1.2.0 - December 2, 2026]

- Nintendo videos (asked by larsenv, with quatric's decoders): Mobiclip .mo
  from Wii games, THP from GameCube and Wii games, Flipnotes from the DSi
  (.ppm) and the 3DS (.kwz). Flipnotes start again with no pause, as on the
  console: Settings → Videos → Flipnotes chooses Loop or Once.
- Online Video Smoothness, new in Settings → Online Media and Radio: YouTube
  and the other web videos of Online Media have their own setting, Normal by
  default (the deblocking filter stays on up to 640x480: no more squares on
  YouTube). Channel Smoothness is for the TV channels only and has a Normal
  level too.
- Slow videos (a song with only its album cover, a few frames a second): the
  pointer and the bar move smoothly.
- Subtitles at the top and at the bottom of the screen move each with its own
  edge of the picture (a sign at the top no longer moves the dialogue).
- Next and previous on a video that repeats go to the next file, without
  "Loading..." left on the screen; a video reached with next or auto-play
  gets its own settings.
- Fixed: after many videos some background checks had no room.

Also in this version (1.1.3 was not released):

- Subtitles of internet videos given by a list (YouTube from RiiTube): the
  video starts at once and the subtitles come a few seconds later, in the
  language of Settings → Subtitles → Language, or of the menus when it is
  empty; in "Audio and subtitles" they are named by their language.
- Subtitles follow the picture format, keep their size and shape and stay
  away from the edges of the screen; videos with subtitles play smoother;
  music notes and emoji in subtitles.
- Emoji in titles (YouTube, files, DLNA, radios): the common ones are drawn,
  the others, flags and skin tones are taken away instead of boxes.
- Heavy Video Smoothness Normal: large H.264 videos and heavy scenes play
  smoother.
- TV channels and some MKV files no longer play at double speed; a live
  channel that starts without sound no longer stays behind; Pluto TV
  channels are steadier.
- Online Media: back from a video the list is not downloaded again; the path
  shows the list's own title; series in a list open as lists; B while a web
  video connects again goes back at once.
- The title in the video bar scrolls at a steady pace, also after standby.
- Zoom of the Interface up to 110%; the DVD motor stops when the disc is not
  used.
- Fixed: a crash opening a video after one with subtitles, a crash opening
  some web lists, a freeze pausing some wide videos with the screensaver; if
  the video player stops responding, a message says to restart instead of
  the menu waiting for ever.

[WiiMC+ 1.1.2 - December 1, 2026]

- Manual settings next to Calibrate the TV, each in its section: Double
  Strike (240p), Deflicker, Picture Width and Visible Area in Screen; Sharper
  HD Videos and Sound Delay in Videos; Interlaced Videos in DVD.
- Calibrate the TV: on a tube TV in 480p (component cable) the deflicker
  stays off, for a sharp picture.
- Look, Lists, Rows: Medium and Compact rows show more files and more of
  each name.

[WiiMC+ 1.1.1 - November 29, 2026]

- Fixed a crash when opening large web lists (over 8 KB) in Online Media.
- Long videos and songs (an hour or more): the times no longer cover the
  progress line.
- Online Media: moving to the next video no longer shows the TV channel
  buttons and LIVE for a moment.
- Online Media and RiiTube: the next video played by itself shows its name
  from the list, not its address or ID.

[WiiMC+ 1.1.0 - November 28, 2026]

- A new look, with themes (black, white, paper and the WiiMC Classic theme)
  and 16:9 support.
- Simpler settings in 12 sections, and Calibrate the TV.
- European videos at 576p (component cable), with a test that goes back by
  itself.
- Subtitles: a font for each alphabet, forced subtitles, WebVTT, subtitles
  from DLNA servers.
- Music: queue, shuffle, repeat, music and radio without a break, favourite
  radios.
- RiiTube: videos start sooner, with their length and seeking in the
  downloaded part.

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
