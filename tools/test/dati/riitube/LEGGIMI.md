# Simulatore di RiiTube (per il banco di WiiMC+)

Due server finti che rispondono come RiiTube (riitube.rc24.xyz), per provare WiiMC+ al banco con Dolphin senza YouTube.
Scrivono le intestazioni HTTP **in minuscolo**, come Cloudflare davanti al RiiTube vero (`content-length`, `content-language`).
Con le maiuscole il problema del 02/12 non si vedeva: WiiMC+ leggeva solo `Content-Length` e i sottotitoli arrivavano vuoti.
`RIITUBE_CF_HEADERS=0` le rimette come scritte nel codice.

## riitube_finto.py: il RiiTube di prima (tools/test/ nel progetto)
- Liste M3U/PLX e video **senza lunghezza e senza salti**, chiusi alla fine: com'era il server reale il 28/11.
- Uso: `riitube_finto.py <video> <porta> <host dei link> <file modo> [attesa s]`. Nel banco lo avvia `sh tools/test/server.sh accendi riitube` (porta 8095).
- Modi (`server.sh modo riitube <m>`): `veloce`, `lento` (1,5× il bit rate), `taglia` (chiude il video e risponde dopo 60 s).

## riitube_canali.py: il RiiTube di adesso (tools/riitube-canali/ nel progetto)
- `/wiimc/?q=` ricerca (con i canali in cima), `/wiimc/?channel=` pagina di un canale, `/video/wii/?q=` video con **byte range** (salti), `/subs/wii/?q=&lang=` sottotitoli SRT con `content-language`. Dettagli in README.md.
- Senza variabili usa yt-dlp e YouTube veri (dal datacenter di solito YouTube blocca). Per il banco si usa finto:

```
RIITUBE_FAKE_SOURCE=/srv/prove-extra/yt/yt18.mp4 \
RIITUBE_FAKE_SUBS=/srv/prove-extra/yt/auto-it.vtt \
RIITUBE_FAKE_SUBS_DELAY=8 \
setsid python3 tools/riitube-canali/riitube_canali.py 8096 0.0.0.0 > /tmp/riitube8096.log 2>&1 &
```

- `RIITUBE_FAKE_SOURCE`: l'MP4 dato come video di ogni ID (byte range compresi). `RIITUBE_FAKE_RATE`: velocità di invio.
- `RIITUBE_FAKE_SUBS`: il VTT dato come sottotitoli di ogni video (convertito in SRT); `RIITUBE_FAKE_SUBS_LANG` la lingua dichiarata (predefinita `it`); `RIITUBE_FAKE_SUBS_DELAY` i secondi di attesa (il vero ci mette 6–20 s la prima volta).
- **Tiene in cache i sottotitoli**: dopo una prova a mano con curl riavviarlo, altrimenti risponde subito.

## Cartella prova/ (nel progetto: tools/test/dati/riitube/; gli scenari in tools/test/scenari/, gli onlinemedia-*.xml in tools/test/dati/)
- `lista.plx` → in `/srv/prove-extra/yt/` (servita dal server web del banco come `/extra/yt/lista.plx`): due video sulla 8096, il primo con `subtitle=`. `yt18.mp4` non c'è (28 MB): un MP4 360p qualsiasi (formato 18 di YouTube: H.264 + AAC).
- `lista-riitube-vero.plx` → `/srv/prove-extra/ytvero/lista.plx`: video locale + **sottotitoli dal RiiTube vero**. Le richieste di WiiMC+ per i sottotitoli (http_request, HTTP/1.1) passano Cloudflare anche dal datacenter; i video no (MPlayer usa HTTP/1.0: Cloudflare da lì risponde 426, dalla Wii dell'utente no).
- Scenari: `riitube-sottotitoli-dopo.txt` (server finto lento: il video parte subito, i sottotitoli arrivano dopo e si accendono, nome della lingua nel pannello), `riitube-sottotitoli-cloudflare.txt` (RiiTube vero: deve metterci ~1 s, non 15, e non dare 0 byte). Con i loro `onlinemedia-*.xml` in `tools/test/dati/`.
- I processi in sottofondo muoiono pochi minuti dopo ogni risposta: riavviare server web e simulatore prima delle prove.
