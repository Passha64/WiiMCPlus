# WiiMC+ user guide

🇮🇹 [Guida in italiano](GUIDA-UTENTE.md) · 🇪🇸 [Guía en español](GUIA-USUARIO.md)

Controls for the Wii Remote, the Classic Controller (also Pro) and the
GameCube controller; internet radio and TV channels.

## Three rules to remember

- **1 goes forward, 2 goes back.** In the menu they change area (1 to the
  right, 2 to the left), in the music player they change song, in a video
  they change episode. On the Classic Controller and the GameCube
  controller they are R and L.
- **B is "back".** In a list it goes up one folder, in the music player it
  goes back to the list, in a video it goes back to the menu.
- **Home closes one thing at a time:** first the video paused behind the
  list, then the music, and only at the end WiiMC+. On the GameCube
  controller it is Start.

With the Wii Remote you can also point at the screen and press A on any
button: the video and music bars appear when you point at them.

## In the menus

| What | Wii Remote | Classic | GameCube |
|---|---|---|---|
| Choose (open a folder, start a file) | A | A | A |
| Move the cursor | ↑ ↓ | ↑ ↓ | ↑ ↓ |
| Next / previous page | → ← | → ← | → ← |
| Go back | B | B | B |
| Area to the right / left | 1 / 2 | R / L | R / L |
| Open the music player (when there is music) | hold 1 | hold R | hold R |
| Close: paused video, then music, then WiiMC+ | Home | Home | Start |

The areas follow the buttons at the top: Videos → Music → DVD (if on) →
Online Media → Settings, then again from the start.

A video paused behind the menu is shown in a strip at the bottom: the frame
where you stopped, the title and the time. Play (or a click on the picture
or the title) resumes it, X closes it.

## In the Music list

The playlist is the queue of the music player: songs marked ☑ are already
in it, the one with ▶ is playing.

| What | Wii Remote | Classic | GameCube |
|---|---|---|---|
| Add or remove a song | + (when you let it go) | + | Y |
| Add the whole album (the folder) | hold + about 1 s | hold + | hold Y |
| Empty the playlist (asks first; the song playing stays) | − | − | X |
| Back to the music player | A on the song with ▶, or hold 1 | X, or hold R | Z, or hold R |
| Stop the music | Home | Home | Start |

The strip at the bottom shows the cover, title, artist and time, and with
the pointer: Restart, Play/Pause, Next, play order (Single → Continuous →
Shuffle → Loop → Through), volume and the progress line. The cover or the
title opens the music player. With a network song or a radio the strip also
says "Buffering 45%", "Reconnecting..." or "No data" when it waits.

## In the music player

The screen with the cover on the left and the queue on the right.

| What | Wii Remote | Classic | GameCube |
|---|---|---|---|
| Pause / play | A | A | A |
| Next / previous song | 1 / 2 | R / L | R / L |
| Move in the song | → ← | → ← | → ← |
| Move the cursor in the queue | ↑ ↓ (held: faster) | ↑ ↓ | ↑ ↓ |
| Play the song under the cursor | ↑ ↓ then A | ↑ ↓ then A | ↑ ↓ then A |
| Song menu: Move / Remove | hold A on the song | hold A | hold A |
| Volume | + / − | + / − | — |
| Back to the list | B | B | B |
| Stop the music | Home | Home | Start |

If the pointer is on a song or a button, A presses that. With nothing
playing, Play or Next starts the playlist from its first song (a random one
in Shuffle).

## During a video

| What | Wii Remote | Classic | GameCube |
|---|---|---|---|
| Pause / play | A | A | A |
| Volume | + / − | + / − | Y / X |
| Move in the video | → ← | → ← | → ← |
| Next / previous episode | 1 / 2 | R / L | R / L |
| Change subtitles | ↑ | ↑ | ↑ |
| Change audio track | ↓ | ↓ | ↓ |
| Back to the menu | B alone, or Home | B alone, or Home | Start |
| Zoom the picture | hold B + arrows | hold B + arrows | hold Z + arrows |
| Keep the bar visible | hold B + 1 | hold B + R | B |

The video bar has: progress (press A where you want to go), volume,
previous and next video (dimmed when there is none), back 10 s, pause,
forward 30 s. The jumps are set in Settings → Videos.

With a DVD, 2 (L) opens the disc menu.

## Moving with the arrows

Right and Left work like the volume, in videos and in the music player:
one press moves 5 seconds; holding, the point keeps moving and speeds up;
the bar shows where you will land, and the jump happens when you let go.

## Network: your PC and media servers

- **SMB (Windows or NAS shared folders) and FTP:** Settings → Network →
  Add SMB Share / Add FTP Site. The share then appears among the sources of
  Videos and Music.
- **DLNA / UPnP media servers** (e.g. a NAS, Plex, MiniDLNA, a router) are
  found by themselves and appear among the sources.

## Internet radio and TV channels

- **Online Media** has a starting list (`onlinemedia.xml` in
  `apps/wiimcplus`, which you can edit) and **My Lists**.
- **My Lists:** copy the `.m3u`, `.m3u8` or `.pls` files of radios and TV
  channels into `apps/wiimcplus/lists` (the folder can be changed in
  Settings → Online Media and Radio → Lists Folder). They appear in Online
  Media → My Lists without restarting. Many radio sites offer such a file
  ("listen with an external player"); lists of TV channels are `.m3u` files too.
- A list of anime and video game radios is already there.
- A radio plays in the music strip, with the song title when the station
  sends it; + and − change the volume. A radio on several servers tries the
  next one by itself.
- A TV channel opens like a video. Settings → Online Media and Radio:
  Channel Quality (up to 360p, 480p, 720p or the lowest), Channel Frame
  Dropping, Stop Channels Too Heavy (channels the Wii cannot play smoothly,
  e.g. 1080p, are stopped with a message).

## Useful settings

- Settings → Global → Remote Power Button: "Closes WiiMC" or "Turns Off the
  Remote". With the second one the music keeps playing; any button turns
  the remote on again.
- Settings → Music → Song Names: "File Name" or "Song Title" (from the tags).
- Settings → Global → Diagnostics: leave it on "Off". "Logs" is only for
  sending `wiimc_error_log.txt` (in `apps/wiimcplus`) when something goes
  wrong.

WiiMC+ 1.0.0 by Passha64, made with the help of AI.
