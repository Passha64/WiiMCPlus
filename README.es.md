# WiiMC+

**Un reproductor multimedia para Nintendo Wii: vídeos, música, radios y
canales de TV por internet desde SD, USB, tu PC (SMB, FTP, DLNA) y la web.**

WiiMC+ 1.3.1 está basado en WiiMC 3.1.0, que a su vez está basado en
[WiiMC](https://github.com/dborth/wiimc) de Tantric y rodries y en WiiMC-SS
de Diego A. Por Passha64, hecho con la ayuda de la IA.

> **Nota:** es un proyecto nuevo. No es el antiguo "WIIMC+ Enhancement Pack"
> de cadbusca y no tiene nada que ver con él, aparte del nombre parecido.

🇬🇧 [Read in English](README.md) · 🇮🇹 [Leggi in italiano](README.it.md)

## Capturas de pantalla

| | |
|:-:|:-:|
| ![Reproductor de música: carátula, cola, títulos en japonés](screenshots/music-player.png) | ![Lista de música con la barra de reproducción](screenshots/music-list.png) |
| Reproductor de música: carátula, cola, títulos en japonés | Lista de música con la barra de reproducción |
| ![Reproductor de vídeo](screenshots/video-player.png) | ![Vídeo en pausa: la barra para continuarlo](screenshots/video-resume.png) |
| Reproductor de vídeo | Vídeo en pausa: la barra para continuarlo |
| ![Radio por internet: logo, título de la canción, LIVE](screenshots/online-radio.png) | ![Opciones en 12 secciones, Calibrar la TV](screenshots/settings.png) |
| Radio por internet: logo, título de la canción, LIVE | Opciones en 12 secciones, Calibrar la TV |
| ![El tema WiiMC Classic](screenshots/classic-theme.png) | ![Elegir un tema](screenshots/themes.png) |
| El tema WiiMC Classic | Elegir un tema |

*Capturadas con el emulador Dolphin. Vídeo: Big Buck Bunny, © Blender Foundation, CC BY 3.0.<br>
Álbum: Meiko Nakahara, Coconuts House (1982); portada © de sus respectivos propietarios.*

## Descarga e instalación

1. Descarga `WiiMCPlus-1.3.1.zip` desde la página [Releases](../../releases).
2. Copia la carpeta `apps` en la raíz de la tarjeta SD o de la memoria USB.
   Si estás actualizando, combínala con la que ya está: las opciones y las
   listas se conservan.
3. Inicia WiiMC+ desde el Homebrew Channel.

WiiMC+ está en `apps/wiimcplus`, así que puede convivir con un WiiMC antiguo
en `apps/wiimc`. En el primer inicio copia del WiiMC antiguo la carpeta
`lists`. La lista antigua de Medios online (`onlinemedia.xml`) no se copia:
si la quieres, cópiala tú en `apps/wiimcplus`.

**Canal para el menú de Wii (opcional):** `WiiMCPlus-Channel-Installer-1.1.0.zip`,
también en Releases, instala un canal de WiiMC+. Copia su carpeta `apps` en
la tarjeta SD e inicia el instalador desde el Homebrew Channel. El canal
inicia WiiMC+ desde la tarjeta SD, así que sirve también para la 1.3.1. Un
canal antiguo de WiiMC puede quedarse: sigue abriendo el WiiMC antiguo.

Si después de una actualización WiiMC+ no arranca bien, mantén pulsado **B**
mientras se inicia: vuelve al tema predeterminado y desactiva el 576p.

## Qué incluye

**Aspecto**
- Temas: negro, blanco, papel y el tema WiiMC Classic, para TV 16:9 y 4:3 /
  de tubo.
- Calibrar la TV: el tipo de TV, por dónde sale el sonido y los bordes de la
  pantalla en pocos pasos.
- Vídeos europeos a 576p (cable de componentes), con una prueba que vuelve
  atrás sola si la TV no lo admite.

**Música**
- Un reproductor de música con la portada, la cola (lista de reproducción) y
  el tiempo; las canciones se pueden mover o quitar de la cola.
- Una pequeña barra con portada, título y controles mientras navegas.
- Títulos de las canciones desde las etiquetas, orden de pistas, aleatorio
  sin repeticiones, salvapantallas con portada y reloj pensado para
  televisores de tubo.
- Cola, aleatorio, repetir, música y radio sin cortes, radios favoritas.

**Vídeo**
- DVD vídeo con los menús del disco (puntero o flechas, botones iluminados
  como los dibuja el disco), su audio y sus subtítulos, escena y episodio
  anterior/siguiente.
- Copias de DVD en cualquier Wii: archivos .iso y carpetas VIDEO_TS desde SD,
  USB o una carpeta de red (SMB), con sus menús, como desde el disco.
- Episodio anterior/siguiente, puntos de reanudación, avance con las flechas.
- Una barra con el fotograma, el título y el tiempo al volver a la lista con
  el vídeo en pausa.
- Vídeos de Nintendo: Mobiclip (.mo) y THP de los juegos de Wii y GameCube,
  Flipnote de la DSi (.ppm) y de la 3DS (.kwz), que se repiten como en la
  consola.
- Formatos antiguos: RealMedia (.rm, .rmvb), Smacker (.smk), Cinepak, MS
  Video 1, Indeo 3, además de los AVI DivX/XviD.
- Subtítulos y pistas de audio, corrección de formato, "16:9 en TV 4:3".
- Subtítulos: una fuente para cada alfabeto, subtítulos forzados, WebVTT,
  subtítulos de servidores DLNA.
- RiiTube: los vídeos empiezan antes, con su duración y el avance en la parte
  ya descargada.

**Red**
- Recursos compartidos SMB2/SMB3 (SMB1 como reserva), FTP y servidores
  multimedia DLNA/UPnP encontrados automáticamente.
- Sitios https (Mbed TLS), reconexión tras una pausa larga, búfer inteligente.

**Radios y canales de TV por internet**
- "Mis listas": pon los archivos `.m3u`, `.m3u8` o `.pls` de radios y
  canales de TV en `apps/wiimcplus/lists` y aparecen en Medios online.
- Canales HLS en directo, también cifrados AES-128; una radio en varios
  servidores; título de la canción desde la emisión; estado del búfer y de
  la reconexión en la barra.
- Incluye una lista de radios de anime y videojuegos.

**Todo lo demás**
- Menú en 11 idiomas: inglés, español, francés, alemán, italiano,
  portugués, portugués de Brasil, ruso, ucraniano, búlgaro y japonés. Se
  muestran nombres en japonés, chino, coreano y cirílico (las fuentes se
  cargan solo cuando hacen falta).
- Wii Remote, Classic Controller (también Pro) y mando de GameCube.
- Opciones en 12 secciones, con modo normal y avanzado.

Los controles, las radios y los canales de TV se explican en la
[guía de uso](GUIA-USUARIO.md).

## Notas

- El DVD vídeo funciona en las Wii cuyo lector lee DVD de vídeo (los primeros
  modelos) y necesita los registros Hollywood abiertos: inicia WiiMC+ desde su
  canal o desde su entrada en el Homebrew Channel. Las copias de DVD (.iso,
  carpetas VIDEO_TS) funcionan en todas las Wii, desde SD, USB o SMB. Una
  copia todavía protegida (cifrada) puede no funcionar: la copia debe estar
  descifrada.
- Los enlaces de YouTube de algunas listas pasan por servicios externos (por
  ejemplo RiiTube), no por WiiMC+: si uno deja de funcionar, la causa es el
  servicio.
- Las traducciones al ruso, ucraniano y búlgaro son nuevas: las correcciones
  son bienvenidas.
- Adaptador de red USB junto con un disco duro alimentado solo por USB: no
  compatible si los dos están conectados al arrancar. Los puertos USB de la
  Wii no pueden alimentar a los dos: pantalla negra después del "Cargando"
  del canal, o red y disco que no funcionan. Conecta el disco después de que
  WiiMC+ haya arrancado (se encuentra en pocos segundos), o aliméntalo con un
  hub USB con alimentación o con su propia fuente (entonces no hay límite).
  Las memorias USB consumen poco y funcionan bien. El Wi-Fi también funciona,
  pero el Wi-Fi de la Wii es débil: para los vídeos el cable es mucho más
  estable.
- ¿Problemas? Pon Opciones → General → Diagnóstico en "Registros", repite lo
  que falló y envía `apps/wiimcplus/wiimc_error_log.txt`.
  Si WiiMC+ se queda en negro al arrancar, envía también `boot_log_prev.txt`
  de la misma carpeta: muestra dónde se paró el arranque.

## Apoyo

WiiMC+ es gratis. Si te gusta, puedes apoyarme o invitarme a un café en
[Patreon](https://www.patreon.com/cw/Passha64). Novedades, preguntas y
errores: [u/Passha64 en Reddit](https://www.reddit.com/user/Passha64/).

## Compilar

El código se compila con devkitPPC y libogc2 en Docker:

```
docker run --rm -v "$PWD":/src -w /src ghcr.io/extremscorner/libogc2@sha256:d575dc7fc373ffcc77248fecf91501117b31650680a985358578cf506ab9af57 make
```

El resultado es `executables/wiimc.dol` (cópialo como
`apps/wiimcplus/boot.dol`).

## Licencias

WiiMC+ es software libre bajo la GNU General Public License v3 (`LICENSE`).
Incluye MPlayer y FFmpeg (GPL), libsmb2 de Ronnie Sahlberg (LGPL 2.1) para
SMB2/SMB3, Mbed TLS (Apache 2.0) para https y las fuentes Exo 2 y Noto Sans
CJK (SIL Open Font License). Los decodificadores Mobiclip y Flipnote vienen
de [wii-mobiclip-player](https://github.com/quatric/wii-mobiclip-player) de
quatric (MIT).

El historial de versiones está en el [README en inglés](README.md#update-history).
