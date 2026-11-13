# WiiMC+

**Un lettore multimediale per Nintendo Wii: video, musica, radio e canali TV
via internet da SD, USB, dal tuo PC (SMB, FTP, DLNA) e dal web.**

WiiMC+ 1.0.0 è basato su WiiMC 3.1.0, che a sua volta è basato su
[WiiMC](https://github.com/dborth/wiimc) di Tantric e rodries e su WiiMC-SS
di Diego A. Di Passha64, realizzato con l'aiuto dell'IA.

🇬🇧 [Read in English](README.md) · 🇪🇸 [Leer en español](README.es.md)

## Immagini

| | |
|:-:|:-:|
| ![Riproduttore musica: copertina, brani, titoli giapponesi](screenshots/music-player.png) | ![Lista della musica con la striscia](screenshots/music-list.png) |
| Riproduttore musica: copertina, brani, titoli giapponesi | Lista della musica con la striscia |
| ![Radio online: logo della stazione e titolo del brano](screenshots/online-radio.png) | ![Riproduttore video](screenshots/video-player.png) |
| Radio online: logo della stazione e titolo del brano | Riproduttore video |
| ![Video in pausa: la striscia per riprenderlo](screenshots/video-resume.png) | ![Sorgenti: scheda SD e rete (DLNA)](screenshots/sources.png) |
| Video in pausa: la striscia per riprenderlo | Sorgenti: scheda SD e rete (DLNA) |

*Catturate con l'emulatore Dolphin. Video: Big Buck Bunny, © Blender Foundation, CC BY 3.0.<br>
Album: Meiko Nakahara, Coconuts House (1982); copertina © dei rispettivi proprietari.*

## Scaricare e installare

1. Scarica `WiiMCPlus-1.0.0.zip` dalla pagina [Releases](../../releases).
2. Copia la cartella `apps` nella radice della scheda SD o della chiavetta USB.
3. Avvia WiiMC+ dall'Homebrew Channel.

WiiMC+ sta in `apps/wiimcplus`, quindi può restare accanto a un vecchio WiiMC
in `apps/wiimc`. Al primo avvio copia dal vecchio WiiMC la lista dei Media
online e la cartella `lists`.

**Canale per il menu Wii (facoltativo):**
`WiiMCPlus-Channel-Installer-1.0.0.zip`, sempre nella pagina Releases,
installa un canale WiiMC+. Copia la sua cartella `apps` sulla SD e avvia
l'installer dall'Homebrew Channel. Un vecchio canale WiiMC può restare:
continua ad aprire il vecchio WiiMC.

## Cosa c'è dentro

**Musica**
- Un riproduttore musicale con copertina, coda (playlist) e tempo; le canzoni
  si possono spostare o togliere dalla coda.
- Una piccola striscia con copertina, titolo e comandi mentre sfogli i file.
- Titoli delle canzoni dai tag, ordine delle tracce, casuale senza ripetizioni,
  salvaschermo con copertina e orologio pensato per i televisori a tubo.

**Video**
- Episodio precedente/successivo, punti di ripresa, spostamento con le frecce.
- Una striscia con il fotogramma, il titolo e il tempo quando torni
  all'elenco con il video in pausa.
- Sottotitoli e tracce audio, correzione del formato, "16:9 su TV 4:3".

**Rete**
- Condivisioni SMB2/SMB3 (SMB1 come riserva), FTP e media server DLNA/UPnP
  trovati da soli.
- Siti https (Mbed TLS), riconnessione dopo una pausa lunga, buffering
  intelligente.

**Radio e canali TV via internet (IPTV)**
- "Le mie liste": metti i file `.m3u`, `.m3u8` o `.pls` di radio e canali TV
  in `apps/wiimcplus/lists` e compaiono in Media online.
- Canali HLS in diretta, anche cifrati AES-128; una radio su più server;
  titolo della canzone dal flusso; buffering e riconnessione mostrati nella
  striscia.
- Inclusa una lista di radio anime e videogiochi.

**Tutto il resto**
- Menu in 11 lingue: inglese, spagnolo, francese, tedesco, italiano,
  portoghese, portoghese brasiliano, russo, ucraino, bulgaro e giapponese.
  I nomi in giapponese, cinese, coreano e cirillico si vedono (i font si
  caricano solo quando servono).
- Wii Remote, Classic Controller (anche Pro) e controller GameCube.
- Impostazioni a sezioni, con modalità normale e avanzata.

I comandi, le radio e i canali TV sono spiegati nella
[guida d'uso](GUIDA-UTENTE.md).

## Note

- La riproduzione dei DVD non è provata. Ha bisogno dei registri Hollywood
  aperti: avvia WiiMC+ dal suo canale o dalla sua voce nell'Homebrew Channel.
- I link YouTube di alcune liste passano da servizi esterni (per esempio
  RiiTube), non da WiiMC+: se uno smette di funzionare, la causa è il servizio.
- Le traduzioni in russo, ucraino e bulgaro sono nuove: le correzioni sono
  benvenute.
- Problemi? Metti Impostazioni → Globali → Diagnostica su "Registri", ripeti
  quello che non andava e manda `apps/wiimcplus/wiimc_error_log.txt`.

## Sostegno

WiiMC+ è gratis. Se ti piace puoi sostenermi o offrirmi un caffè su
[Patreon](https://www.patreon.com/cw/Passha64). Novità, domande e
segnalazioni: [u/Passha64 su Reddit](https://www.reddit.com/user/Passha64/).

## Compilare

Il codice si compila con devkitPPC e libogc2 in Docker:

```
docker run --rm -v "$PWD":/src -w /src ghcr.io/extremscorner/libogc2@sha256:d575dc7fc373ffcc77248fecf91501117b31650680a985358578cf506ab9af57 make
```

Il risultato è `executables/wiimc.dol` (da copiare come
`apps/wiimcplus/boot.dol`).

## Licenze

WiiMC+ è software libero sotto la GNU General Public License v3 (`LICENSE`).
Contiene MPlayer e FFmpeg (GPL), libsmb2 di Ronnie Sahlberg (LGPL 2.1) per
SMB2/SMB3, Mbed TLS (Apache 2.0) per https e i font Exo 2 e Noto Sans CJK
(SIL Open Font License).

La storia delle versioni è nel [README in inglese](README.md#update-history).
