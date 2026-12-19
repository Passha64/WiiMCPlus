# Automatic tests in Dolphin

WiiMC+ runs in Dolphin on a virtual screen, a scenario presses the remote's
buttons, the test servers (SMB, FTP, DLNA, web) can be switched on and off
while it runs, and the log decides whether the test passed. Idea taken from
WiiFin's `tools/test`; everything here is our own.

## How it works

* **Test build** (`make TEST=1` → `executables/wiimc-test.dol`, objects in
  `build-test/`): the same WiiMC+ plus `source/main/testmode.cpp`, which reads
  `apps/wiimcplus/test/scenario.txt` from the SD card and plays it from inside
  `UpdatePads()`, as if somebody held the remote. The normal build has none of
  it (`testmode.h` makes every call an empty inline).
* **Log live**: Dolphin has a USB Gecko in slot B; WiiMC+ already writes every
  message to it (`wiimc.cpp`), and `prova.py` reads them on TCP port 55020.
  On a real Wii nothing changes.
* **`prova.py`** makes Dolphin's SD card (the app as in the release + the
  scenario + its `file-sd` files), starts the scenario's servers, Xvfb and
  Dolphin (4:3, 640x480, no sound), takes the pictures, runs the `host`
  commands, stops at `fine` and checks the log.

## Once per cloud session

```sh
sh tools/test/prepara.sh /mnt/user-data/uploads/dolphin-2609b-x64.AppImage
docker run --rm -v "$PWD":/src -w /src ghcr.io/extremscorner/libogc2@sha256:d575dc7fc373ffcc77248fecf91501117b31650680a985358578cf506ab9af57 make -j8 TEST=1
```

The AppImage (Linux x86_64) is uploaded by hand: it cannot be downloaded from
the session. Docker Hub is not reachable either, so the servers run as
programs on the session's machine, not in containers.

## Running

```sh
python3 tools/test/prova.py smb        # one scenario (tools/test/scenari/smb.txt)
sh tools/test/tutte.sh                 # all of them, summary in /home/claude/prove/riepilogo.txt
sh tools/test/server.sh stato          # test servers: accendi / spegni <web|smb|ftp|dlna|tutti>
```

Results in `/home/claude/prove/<scenario>/`: `esito.txt` (PASSATA / FALLITA
and why), `log.txt` (WiiMC+'s messages, seconds from the start), `foto/`,
`striscia.png` (the pictures side by side), `sd/` (the SD card afterwards,
with the logs WiiMC+ wrote), `dolphin.txt`.

## Scenario format

One command per line, `#` starts a comment. Times in milliseconds of the
console (a slow emulator makes the run longer, not different).

Played by the console (`testmode.cpp`):

| Command | What it does |
|---|---|
| `aspetta <ms>` | waits |
| `aspetta-log <ms> <testo>` | waits until a log line contains the text (at most ms; then `TIMEOUT`, and the test fails). Lines written since the last press count too |
| `premi <TASTO>[+TASTO] [ms]` | press (default 150 ms), then 150 ms released. Keys: `A B 1 2 PIU MENO HOME SU GIU SINISTRA DESTRA` |
| `punta <x> <y>` | the pointer on screen at x, y (640x480). For a row of a list prefer `punta-riga`; the `puntatore-*` scenarios measure pixels and use Small rows (32 px) |
| `punta-riga <n> [x]` | the pointer on the middle of row n (0 = the first shown) of the list on screen, at x (default 150): the same scenario works with every Row Size. The log of `punta` says which row it hit |
| `puntatore-via` | pointer off the screen (the D-pad moves the selection) |
| `trema <px>` | the hand shakes: the pointer moves by up to px around its place, a new offset every 10 ms (always the same sequence). `trema 0` stops |
| `scendi-al-clic <px>` | while A is held the pointer is px lower (pressing A tilts the remote) |
| `internet-giu <s>` | the internet does not answer for s seconds (the Wii keeps its IP): the look of netretry.cpp fails |
| `internet-prova <ip>` | the test servers (192.0.2.x) count as the internet, and the look at the internet connects to ip:8080 (1.1.1.1 cannot be reached from Dolphin). `@HOST@` is replaced in the scenario too |
| `attesa-rete <s>` | a lost network is waited for s seconds instead of 10 minutes |
| `rete-persa` | the next network source (SMB, FTP, DLNA) fails once and the Wii looks as if it had no IP: as after standby |
| `rete-persa-dispositivo` | the same, for the next connection inside a folder or a file (SMB device, DLNA requests) |
| `rete-bloccata` | the next 3 connections inside folders or files get no answer while the Wii keeps its IP (a stuck network: fix315) |
| `taglia-salvataggio <n>` | the next save stops after step n (1-4) as if the power went: docs/SAFE-SAVING.md |
| `leggi-salvato <file> [testo]` | reads a file of the app folder as a start would (`SafeLoadFile`) and prints `safesave-test: <file> from <copy>, <bytes>, "<testo>" found/missing` |
| `misura-tremolio <ms> [px]` | how far the pointer the menus see moves during ms (after pointer.cpp); with px, more than that fails the test |
| `foto <nome>` | picture of the screen → `foto/NN-nome.png` |
| `host <comando>` | runs `server.sh <comando>`, e.g. `host spegni smb` |
| `segna <testo>` | a mark in the log |
| `fine` | the end: Dolphin is stopped |

Read by `prova.py`:

| Command | What it does |
|---|---|
| `descrizione <testo>` | what the scenario checks |
| `schermo 16:9` | the Wii set to 16:9 (SYSCONF), photos stretched to 854x480 as a 16:9 TV does (default 4:3) |
| `durata <s>` | longest run (default 180) |
| `server <nomi>` | servers on before the start, off after |
| `impostazione <nome> <valore>` | a value of the `settings.default.xml` put on the SD (e.g. `impostazione pointerSteady 2`) |
| `file-sd <file> <dest>` | a file (from `tools/test/` or the repository) to `apps/wiimcplus/<dest>`; in `.xml .txt .m3u .pls` files `@HOST@` becomes the servers' address |
| `atteso <testo>` | the log must contain it |
| `vietato <testo>` | the log must not contain it |
| `massimo <n> <testo>` | the log may contain it at most n times (e.g. `massimo 1 gui: wait window shown`) |

A test also fails when a wait times out, a `[TEST] FAIL` line appears, the scenario does not reach `fine`,
or the log shows an exception.

Useful positions: the top icons are at y 52 (Videos x 69, Music 112, Online
Media 155, Settings 248); list rows start at y 104 and are 32 apart (Videos and Music: y 136, under the line with the path and the Sources button (a house), x about 68, y 106). The
selection follows the pointer, so point at a row before pressing A.

## Test servers (`server.sh`)

All serve `/srv/prove-media` (`make_media.sh`: a counter video in MP4 and
AVI, two MP3 tones, `Musica/lista.m3u`, `radio.m3u` pointing at the web
server, `Video/zz-lungo.mp4`). `dati/settings-rete.xml` (used as `settings.default.xml`) starts in
Videos with the logs on and has one SMB share and one FTP site on them.

| Name | Where | Notes |
|---|---|---|
| `web` | `http://HOST:8080/` | `web_range.py`: python3 http.server with byte ranges (206), as real servers; `modo web muto`: connections taken and never answered |
| `smb` | `//HOST/prova`, user `wii` / `wii` | smbd on 4450 behind `proxy_lento.py` on 445: `host lenta smb <ms>` makes every answer wait (0: normal). A guest share fails: libsmb2 signs the guest session and Samba 4 refuses it |
| `ftp` | `HOST:2121`, `anonymous` | vsftpd, passive 30000-30009 |
| `riitube` | `http://HOST:8095/wiimc/` | `riitube_finto.py`: lists and videos as RiiTube sends them (M3U lists, a PLX search; the video's GET after 6 s, its HEAD at once, octet-stream, no length, no byte ranges, closed at its end); `modo riitube lento` sends it at 1.5 times its bit rate |
| `dlna` | "Prove WiiMC", port 8200 | minidlnad + `ssdp_risposta.py`: in Dolphin the console's search leaves the machine and never comes back to minidlna, so that script answers it |

## Scenarios

| Scenario | Checks |
|---|---|
| `avvio` | starts and reaches the menu |
| `tasti` | pointer, A, D-pad and B: Videos, Settings and back |
| `smb` | SMB share: connects, opens Video, plays the AVI, back |
| `smb-spento` | the SMB server goes away with the folder open: an error with Retry / Cancel, the menu still answers |
| `ftp` | FTP site: opens, plays the AVI |
| `dlna` | the DLNA search finds the test server |
| `radio-web` | `radio.m3u` from SMB plays an MP3 from the web server |
| `smb-puntatore-giu` | A on SMB, then the pointer slides onto the FTP row below: only SMB opens (fix308) |
| `impostazioni-puntatore` | the three pointer settings in Settings > General, in Italian, and their values change |
| `puntatore-senza-aiuti` | control: no help, the pointer 22 px lower at the press: FTP opens (the problem) |
| `puntatore-clic-stabile` | the same with Stable Click: SMB |
| `puntatore-righe-magnetiche` | the same with Sticky Rows: SMB |
| `puntatore-discesa-forte` | 40 px lower (well into FTP): Stable Click still opens SMB |
| `puntatore-tremolio-spento` / `-leggero` / `-forte` | a hand shaking 14 px at the SMB/FTP edge: the pointer moves about 28 / 17 / 12 px; with the filter SMB opens |
| `ftp-rete-persa`, `smb-rete-persa`, `dlna-rete-persa` | the Wii lost its network: opening the source starts it again and opens it at the first try, in one wait window (fix310, fix311) |
| `smb-lenta` | lost network and a slow SMB server: one wait window from A to the list, its text changing (network, connecting, loading) |
| `smb-annulla-video` | a video on a very slow SMB server cancelled with B while opening, then another video: it plays (before: the first one started anyway behind the window and both hung) |
| `smb-annulla-stesso-video` | the same, then the same video again: it plays |
| `smb-annulla-poi-musica` | the same, then the Music area and a song: it plays |
| `smb-lenta-annulla` | B while a very slow SMB server is connecting: back to the sources, the menu answers |
| `dlna-tanti-video` | six DLNA videos one after the other, counting the TCP connections Dolphin has open after each (`server.sh socket`): they must not grow (on 15 Nov: 3, stable) |
| `salvataggio-taglio` | settings.xml saved, then saves cut after step 4 and step 1: the next read uses the new .tmp, then the old file; a normal save keeps the previous one as .bak |
| `salvataggio-rotto-bak` | a half settings.xml and a good .bak in Italian: the start uses the .bak, menu in Italian |
| `dvd-copie-elenco` | DVD copies on SMB (`MEDIA=/srv/prove-dvd`, made by `make_dvd.sh`): the .iso listed without its extension, the VIDEO_TS folder as one entry; both open as a DVD and, back in the list, carry the play icon |
| `salvataggio-ripresa-vuota` | restore_points with only a bad line (no restore point in memory): a settings save empties it |
| `salvataggio-rotto-solo` | a half settings.xml and no copy: the start uses settings.default.xml |
| `righe-piccole` / `righe-normali` | the Small (32 px) and Normal (40 px, default) rows: sources, SMB folder and settings |
| `righe-cambio-insieme` | Row Size changed in Settings: the open list keeps text and rows as they were, leaving the screen everything is bigger |
| `righe-passaggio-normale` | an older settings.xml (no listRowSizeV) with Extra Large rows moves to Normal once and saves listRowSizeV 2 |
| `riitube-video` | RiiTube "Most popular" (M3U with no durations, as the real one): the video told by its headers alone (HEAD) and asked for once, the end of its download is not a lost connection, seeks forward and back inside it, closed without an error |
| `riitube-cerca` | RiiTube, a search (PLX with `type=video` rows, as the real one): the video asked for once, no HEAD, no other check |
| `riitube-iso5` | RiiTube video as a fragmented MP4 "iso5" (default-base-is-moof, today's ffmpeg): the audio read in its place (before: 52 channels, memory gone, video stopped) |
| `thp`, `mo-adpcm`, `mo-fastaudio`, `mo-pcm`, `mo-vorbis`, `mo-salti`, `flip-3ds`, `flip-dsi`, `flip-salti` | Nintendo formats (docs/NINTENDO-FORMATS.md), each with its own `MEDIA` folder (first line of the scenario): picture, sound (`PROVA_AUDIO=1` + `tono.py`), seeks, Flipnotes looping or ending by the setting |
| `impostazioni-flipnote` | Video › Flipnote: Loop, A makes it Once, saved as `flipnoteLoop` 0 |
| `riitube-lento` | RiiTube sending slowly: the video bar shows the part downloaded, long seeks stop where the download has come, a second video after the first (memory) |
| `riitube-servizi` | RiiTube's Vimeo (MP4), Dailymotion (Length 0, MPEG-TS) and TV channels (live fragmented MP4): one request per video, the end of the download is not a lost connection, no seek where the duration is not known |
| `video-web-rete-giu` | a web video (`Video/zz-lungo.mp4`, 5 min at 3 Mbit/s, bigger than the cache) loses the Wii's network for 90 s: "Connection lost", then it goes on from the same second; not the next video |
| `video-web-internet-giu` | the same with the internet missing (`internet-prova`, `internet-giu`) |
| `video-web-server-spento` | the server goes away: tries for 1 minute, "The server did not answer", back to the list, not the next video |
| `video-casa-server-muto` | a home server takes the reconnection and never answers (`server.sh modo web muto`): closed after 8 s, tried again, the video goes on |
| `radio-rete-giu-scritta` | a radio loses the network, menu in Italian: "Connessione persa" in the strip scrolls (pictures 1.5 s apart), then the radio goes on |
| `smb-rete-persa-lungo`, `ftp-rete-persa-lungo` | the long video from SMB / FTP, network and server gone for 60 s, a seek during the wait: "Connection lost" drawn, the video goes on with the seek; no supervisor |
| `ftp-rete-persa-home` | the same from FTP: Home during the wait goes to the menu, Home again closes the video at once (before: closing hung) |
| `ftp-rete-persa-menu` | Home during the wait, the network comes back, Play on the strip: the video goes on from its point |
| `musica-rete-persa-smb`, `musica-rete-persa-ftp` | a long WAV song (`Musica/zz-lungo.wav`) in the music player, network and server gone for 120 s: "Connessione persa" in the player, then the song goes on from its point |
| `radio-chiude-subito` | the radio answers and closes after 2 KB for 25 s (`modo radio flap`): one wait, tries spaced out, "Reconnecting" all along, then it plays |
| `radio-cambia-canali` | the radio's sound goes from mono to stereo (`modo radio stereo`): the audio chain is built again (diagnostics 4) |
| `tv-rete-persa` | a TV channel (HLS, `http://HOST:8080/extra/hls/index.m3u8`, made by make_media.sh) loses the network for 60 s: "Connection lost", no piece counted as failed, then it goes on |
| `video-web-rete-persa-sempre` | the network does not come back: after the wait (`attesa-rete 40`) "The connection was lost for 10 minutes" |
| `puntatore-segue-forte` | with the strong filter a jump of 96 px is followed at once (still within 300 ms) |

## Without Dolphin

`sh tools/test/safesave/prova.sh`: safe saving (`source/utils/safesave.c`)
built on the PC, every power-cut case of docs/SAFE-SAVING.md, 1 second.

## Limits

* Dolphin is not a Wii: timing, memory and the network stack (IOS) differ.
  A passed test says the logic works; the real Wii still has the last word.
* With a USB Gecko present WiiMC+ also writes its logs on exit
  (`SaveLogToSD`), as it would with a real Gecko.
* While a WiiMC+ dialog is open Dolphin does not stop on request: after 30 s
  `prova.py` closes it by force, and `sd/` is then not updated.

## Network manager and radios (docs/NETWORK.md)

* `radio_live.py`: a live station on :8090 (`server radio` in a scenario,
  `vivo-radio.m3u` in the SMB share), ICY metadata, never ends.
  `host modo radio normal|stall|drop|dropoff|off` changes it while a
  scenario runs.
* `rete-giu <s>`: the Wii has no IP for s seconds (the watch must notice).
* Scenarios: `radio-vivo` (reserve before playing), `radio-chiude` (server
  closes: reconnected), `radio-ferma` (server stalls: Buffering, closed after
  8 s, reconnected, on with twice the reserve), `radio-spenta` (server gone:
  30 s of tries, message, nothing else starts), `rete-giu-menu`,
  `smb-lenta-annulla` (B closes the SMB connection being made).

## RiiTube simulator

`riitube_finto.py` (old RiiTube, port 8095) and `tools/riitube-canali/riitube_canali.py` (today's, with channels, seeking and subtitles; fake mode with `RIITUBE_FAKE_*`) answer with header names in small letters, as Cloudflare in front of the real RiiTube (`RIITUBE_CF_HEADERS=0`: as written). How to start them, the lists and the subtitles file: `dati/riitube/LEGGIMI.md`. Scenarios `riitube-sottotitoli-dopo`, `riitube-sottotitoli-cloudflare`.
