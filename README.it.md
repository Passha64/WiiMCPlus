# WiiMC+

**Un lettore multimediale per Nintendo Wii: video, musica, radio e canali TV
via internet da SD, USB, dal tuo PC (SMB, FTP, DLNA) e dal web.**

WiiMC+ 1.3.1 è basato su WiiMC 3.1.0, che a sua volta è basato su
[WiiMC](https://github.com/dborth/wiimc) di Tantric e rodries e su WiiMC-SS
di Diego A. Di Passha64, realizzato con l'aiuto dell'IA.

> **Nota:** è un progetto nuovo. Non è il vecchio "WIIMC+ Enhancement Pack"
> di cadbusca e non ha niente a che fare con lui, a parte il nome simile.

🇬🇧 [Read in English](README.md) · 🇪🇸 [Leer en español](README.es.md)

## Immagini

| | |
|:-:|:-:|
| ![Riproduttore musicale: copertina, coda, titoli giapponesi](screenshots/music-player.png) | ![Elenco della musica con la striscia in riproduzione](screenshots/music-list.png) |
| Riproduttore musicale: copertina, coda, titoli giapponesi | Elenco della musica con la striscia in riproduzione |
| ![Riproduttore video](screenshots/video-player.png) | ![Video in pausa: la striscia per riprenderlo](screenshots/video-resume.png) |
| Riproduttore video | Video in pausa: la striscia per riprenderlo |
| ![Radio su internet: logo, titolo della canzone, LIVE](screenshots/online-radio.png) | ![Impostazioni in 12 sezioni, Calibra la TV](screenshots/settings.png) |
| Radio su internet: logo, titolo della canzone, LIVE | Impostazioni in 12 sezioni, Calibra la TV |
| ![Il tema WiiMC Classic](screenshots/classic-theme.png) | ![La scelta del tema](screenshots/themes.png) |
| Il tema WiiMC Classic | La scelta del tema |

*Catturate con l'emulatore Dolphin. Video: Big Buck Bunny, © Blender Foundation, CC BY 3.0.<br>
Album: Meiko Nakahara, Coconuts House (1982); copertina © dei rispettivi proprietari.*

## Scaricare e installare

1. Scarica `WiiMCPlus-1.3.1.zip` dalla pagina [Releases](../../releases).
2. Copia la cartella `apps` nella radice della scheda SD o della chiavetta
   USB. Se stai aggiornando, uniscila a quella che c'è già: impostazioni e
   liste restano.
3. Avvia WiiMC+ dall'Homebrew Channel.

WiiMC+ sta in `apps/wiimcplus`, quindi può restare accanto a un vecchio WiiMC
in `apps/wiimc`. Al primo avvio copia dal vecchio WiiMC la cartella `lists`.
La vecchia lista dei Media online (`onlinemedia.xml`) non viene copiata: se
la vuoi, copiala tu in `apps/wiimcplus`.

**Canale per il menu Wii (facoltativo):** `WiiMCPlus-Channel-Installer-1.1.0.zip`,
sempre nella pagina Releases, installa un canale WiiMC+. Copia la sua cartella
`apps` sulla scheda SD e avvia l'installer dall'Homebrew Channel. Il canale
avvia WiiMC+ dalla scheda SD, quindi va bene anche con la 1.3.1. Un vecchio
canale WiiMC può restare: continua ad aprire il vecchio WiiMC.

Se dopo un aggiornamento WiiMC+ non parte bene, tieni premuto **B** mentre
si avvia: torna al tema predefinito e spegne il 576p.

## Cosa c'è dentro

**Aspetto**
- Temi: nero, bianco, carta e il tema WiiMC Classic, per TV 16:9 e 4:3 / a
  tubo.
- Calibra la TV: tipo di TV, da dove esce l'audio e bordi dello schermo in
  pochi passi.
- Video europei a 576p (cavo component), con una prova che torna indietro da
  sola se la TV non lo accetta.

**Musica**
- Un riproduttore musicale con copertina, coda (playlist) e tempo; le canzoni
  si possono spostare o togliere dalla coda.
- Una piccola striscia con copertina, titolo e comandi mentre sfogli i file.
- Titoli delle canzoni dai tag, ordine delle tracce, casuale senza ripetizioni,
  salvaschermo con copertina e orologio pensato per i televisori a tubo.
- Coda, casuale, ripeti, musica e radio senza interruzioni, radio preferite.

**Video**
- DVD video con i menu del disco (puntatore o frecce, pulsanti evidenziati
  come li disegna il disco), il suo audio e i suoi sottotitoli, scena ed
  episodio precedente/successivo.
- Copie dei DVD su qualsiasi Wii: file .iso e cartelle VIDEO_TS da SD, USB o
  da una cartella di rete (SMB), con i loro menu, come dal disco.
- Episodio precedente/successivo, punti di ripresa, spostamento con le frecce.
- Una striscia con il fotogramma, il titolo e il tempo quando torni
  all'elenco con il video in pausa.
- Video Nintendo: Mobiclip (.mo) e THP dei giochi Wii e GameCube, Flipnote
  del DSi (.ppm) e del 3DS (.kwz), che si ripetono come sulla console.
- Formati vecchi: RealMedia (.rm, .rmvb), Smacker (.smk), Cinepak, MS Video 1,
  Indeo 3, oltre agli AVI DivX/XviD.
- Sottotitoli e tracce audio, correzione del formato, "16:9 su TV 4:3".
- Sottotitoli: un carattere per ogni alfabeto, sottotitoli forzati, WebVTT,
  sottotitoli dai server DLNA.
- RiiTube: i video partono prima, con la loro durata e lo spostamento nella
  parte già scaricata.

**Rete**
- Condivisioni SMB2/SMB3 (SMB1 come riserva), FTP e media server DLNA/UPnP
  trovati da soli.
- Siti https (Mbed TLS), riconnessione dopo una pausa lunga, buffering
  intelligente.

**Radio e canali TV via internet**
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
- Impostazioni in 12 sezioni, con modalità normale e avanzata.

I comandi, le radio e i canali TV sono spiegati nella
[guida d'uso](GUIDA-UTENTE.md).

## Note

- I DVD video funzionano sulle Wii il cui lettore legge i DVD video (i primi
  modelli) e hanno bisogno dei registri Hollywood aperti: avvia WiiMC+ dal suo
  canale o dalla sua voce nell'Homebrew Channel. Le copie dei DVD (.iso,
  cartelle VIDEO_TS) funzionano su tutte le Wii, da SD, USB o SMB. Una copia
  ancora protetta (cifrata) potrebbe non funzionare: la copia va decifrata.
- I link YouTube di alcune liste passano da servizi esterni (per esempio
  RiiTube), non da WiiMC+: se uno smette di funzionare, la causa è il servizio.
- Le traduzioni in russo, ucraino e bulgaro sono nuove: le correzioni sono
  benvenute.
- Adattatore di rete USB insieme a un disco rigido alimentato solo dall'USB:
  non supportato se sono collegati tutti e due all'avvio. Le porte USB della
  Wii non riescono ad alimentarli entrambi: schermo nero dopo il "Caricamento"
  del canale, oppure rete e disco che non funzionano. Collega il disco dopo
  l'avvio di WiiMC+ (viene trovato in pochi secondi), oppure alimentalo con un
  hub USB alimentato o con il suo alimentatore (allora non ci sono limiti). Le
  chiavette USB consumano poco e vanno bene. Funziona anche il Wi-Fi, ma il
  Wi-Fi della Wii è debole: per i video il cavo è molto più stabile.
- Problemi? Metti Impostazioni → Generale → Diagnostica su "Registri", ripeti
  quello che non andava e manda `apps/wiimcplus/wiimc_error_log.txt`.
  Se WiiMC+ resta nero durante l'avvio, manda anche `boot_log_prev.txt` dalla
  stessa cartella: mostra dove si è fermato l'avvio.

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
(SIL Open Font License). I decoder Mobiclip e Flipnote vengono da
[wii-mobiclip-player](https://github.com/quatric/wii-mobiclip-player) di
quatric (MIT).

La storia delle versioni è nel [README in inglese](README.md#update-history).
