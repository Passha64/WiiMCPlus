# Guida d'uso di WiiMC+

🇬🇧 [User guide in English](USER-GUIDE.md) · 🇪🇸 [Guía en español](GUIA-USUARIO.md)

I comandi del Wii Remote, del Classic Controller (anche Pro) e del controller
GameCube; radio e canali TV via internet.

## Tre regole da ricordare

- **1 va avanti, 2 torna indietro.** Nel menu cambiano sezione (1 a destra,
  2 a sinistra), nel riproduttore musicale cambiano canzone, nel video
  cambiano episodio. Sul Classic Controller e sul GameCube sono R e L.
- **B è «indietro».** Nella lista risale di una cartella, nel riproduttore
  torna all'elenco, nel video torna al menu.
- **Home chiude una cosa alla volta:** prima il video in pausa dietro
  l'elenco, poi la musica, e solo alla fine WiiMC+. Sul GameCube è Start.

Col Wii Remote puoi anche puntare lo schermo e premere A su qualsiasi
pulsante: le barre del video e della musica compaiono quando le punti.

## Nei menu

| Cosa fai | Wii Remote | Classic | GameCube |
|---|---|---|---|
| Scegliere (aprire una cartella, avviare un file) | A | A | A |
| Muovere il cursore | ↑ ↓ | ↑ ↓ | ↑ ↓ |
| Pagina successiva / precedente | → ← | → ← | → ← |
| Tornare indietro | B | B | B |
| Sezione a destra / a sinistra | 1 / 2 | R / L | R / L |
| Aprire il riproduttore musicale (se c'è musica) | 1 tenuto premuto | R tenuto | R tenuto |
| Chiudere: video in pausa, poi musica, poi WiiMC+ | Home | Home | Start |

Le sezioni seguono i pulsanti in alto: Video → Musica → DVD (se attivo) →
Media online → Impostazioni, e poi si ricomincia.

Un video in pausa dietro il menu compare in una striscia in basso: il
fotogramma dove ti sei fermato, il titolo e il tempo. Play (o un clic sul
fotogramma o sul titolo) lo riprende, la X lo chiude.

## Nella lista Musica

La playlist è la coda del riproduttore musicale: le canzoni spuntate ☑ ci
sono già, quella con ▶ sta suonando.

| Cosa fai | Wii Remote | Classic | GameCube |
|---|---|---|---|
| Mettere o togliere una canzone | + (quando lo lasci) | + | Y |
| Aggiungere tutto l'album (la cartella) | + tenuto ~1 s | + tenuto | Y tenuto |
| Svuotare la playlist (chiede conferma; la canzone in corso resta) | − | − | X |
| Tornare al riproduttore | A sulla canzone con ▶, oppure 1 tenuto | X, oppure R tenuto | Z, oppure R tenuto |
| Fermare la musica | Home | Home | Start |

La striscia in basso mostra copertina, titolo, artista e tempo, e col
puntatore: Riavvia, Riproduci/Pausa, Successivo, modo di riproduzione
(Riproduzione singola → Riproduzione continua → Casuale → Ripetizione → In ordine), volume e la linea
di avanzamento. La copertina o il titolo aprono il riproduttore. Con una
canzone in rete o una radio la striscia scrive anche "Buffering 45%",
"Riconnessione..." o "Nessun dato" quando aspetta.

## Nel riproduttore musicale

La schermata con la copertina a sinistra e la coda a destra.

| Cosa fai | Wii Remote | Classic | GameCube |
|---|---|---|---|
| Pausa / ripresa | A | A | A |
| Canzone successiva / precedente | 1 / 2 | R / L | R / L |
| Spostarsi nella canzone | → ← | → ← | → ← |
| Muovere il cursore nella coda | ↑ ↓ (tenuti: più veloce) | ↑ ↓ | ↑ ↓ |
| Suonare la canzone sotto il cursore | ↑ ↓ poi A | ↑ ↓ poi A | ↑ ↓ poi A |
| Menu della canzone: Sposta / Togli | A tenuto sulla canzone | A tenuto | A tenuto |
| Volume | + / − | + / − | — |
| Tornare all'elenco | B | B | B |
| Fermare la musica | Home | Home | Start |

Se il puntatore è su una canzone o su un pulsante, A preme quello. Con niente
in riproduzione, Play o Successivo fanno partire la playlist dalla prima
canzone (una a caso in Casuale).

## Durante un video

| Cosa fai | Wii Remote | Classic | GameCube |
|---|---|---|---|
| Pausa / ripresa | A | A | A |
| Volume | + / − | + / − | Y / X |
| Spostarsi nel video | → ← | → ← | → ← |
| Episodio successivo / precedente | 1 / 2 | R / L | R / L |
| Cambiare sottotitoli | ↑ | ↑ | ↑ |
| Cambiare traccia audio | ↓ | ↓ | ↓ |
| Tornare al menu | B da solo, oppure Home | B da solo, oppure Home | Start |
| Allargare / stringere l'immagine | B tenuto + frecce | B tenuto + frecce | Z tenuto + frecce |
| Tenere la barra sempre visibile | B tenuto + 1 | B tenuto + R | B |

La barra del video ha: avanzamento (premi A dove vuoi andare), volume, video
precedente e successivo (spenti quando non c'è), indietro 10 s, pausa,
avanti 30 s. I salti si cambiano in Impostazioni → Video.

Con un DVD, 2 (L) apre il menu del disco.

## Spostarsi con le frecce

Destra e Sinistra funzionano come il volume, nel video e nel riproduttore:
una pressione sposta di 5 secondi; tenendo premuto il punto continua a
muoversi e accelera; la barra mostra dove arriverai e il salto avviene quando
lasci il tasto.

## Rete: il tuo PC e i media server

- **SMB (cartelle condivise di Windows o di un NAS) e FTP:** Impostazioni →
  Rete → Aggiungi SMB / Aggiungi FTP. La condivisione compare poi tra le
  sorgenti di Video e Musica.
- **I media server DLNA / UPnP** (per esempio un NAS, Plex, MiniDLNA, un
  router) si trovano da soli e compaiono tra le sorgenti.

## Radio e canali TV via internet

- **Media online** ha una lista iniziale (`onlinemedia.xml` in
  `apps/wiimcplus`, che puoi modificare) e **Le mie liste**.
- **Le mie liste:** copia i file `.m3u`, `.m3u8` o `.pls` di radio e canali
  TV in `apps/wiimcplus/lists` (la cartella si cambia in Impostazioni → Media
  online e radio → Cartella delle liste). Compaiono in Media online → Le mie
  liste senza riavviare. Molti siti di radio danno un file così ("ascolta con
  un lettore esterno"); anche le liste di canali TV sono file `.m3u`.
- C'è già una lista di radio anime e videogiochi.
- Una radio suona nella striscia della musica, con il titolo della canzone
  quando la stazione lo manda; + e − cambiano il volume. Una radio su più
  server prova da sola il successivo.
- Un canale TV si apre come un video. Impostazioni → Media online e radio:
  Qualità dei canali (fino a 360p, 480p, 720p o la più bassa), Salto
  fotogrammi (canali), Ferma canali troppo pesanti (i canali che la Wii non
  riesce a mostrare bene, per esempio in 1080p, si fermano con un messaggio).

## Impostazioni utili

- Impostazioni → Globali → Tasto accensione telecomando: «Chiude WiiMC»
  oppure «Spegne il telecomando». Con la seconda la musica continua; per
  riaccendere il telecomando basta un suo tasto qualsiasi.
- Impostazioni → Musica → Nomi delle canzoni: «Nome del file» oppure «Titolo
  della canzone» (dai tag).
- Impostazioni → Globali → Diagnostica: lasciala su «Off». «Registri» serve
  solo per mandare `wiimc_error_log.txt` (in `apps/wiimcplus`) quando
  qualcosa non va.

WiiMC+ 1.0.0 di Passha64, realizzato con l'aiuto dell'IA.
