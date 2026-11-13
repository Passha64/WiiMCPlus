# Guía de uso de WiiMC+

🇬🇧 [User guide in English](USER-GUIDE.md) · 🇮🇹 [Guida in italiano](GUIDA-UTENTE.md)

Los controles del Wii Remote, del Classic Controller (también Pro) y del
mando de GameCube; radios y canales de TV por internet.

## Tres reglas para recordar

- **1 avanza, 2 retrocede.** En el menú cambian de sección (1 a la derecha,
  2 a la izquierda), en el reproductor de música cambian de canción, en un
  vídeo cambian de episodio. En el Classic Controller y en el GameCube son
  R y L.
- **B es «atrás».** En una lista sube una carpeta, en el reproductor vuelve
  a la lista, en un vídeo vuelve al menú.
- **Home cierra una cosa cada vez:** primero el vídeo en pausa detrás de la
  lista, luego la música y solo al final WiiMC+. En el GameCube es Start.

Con el Wii Remote también puedes apuntar a la pantalla y pulsar A sobre
cualquier botón: las barras del vídeo y de la música aparecen al apuntarlas.

## En los menús

| Qué haces | Wii Remote | Classic | GameCube |
|---|---|---|---|
| Elegir (abrir una carpeta, iniciar un archivo) | A | A | A |
| Mover el cursor | ↑ ↓ | ↑ ↓ | ↑ ↓ |
| Página siguiente / anterior | → ← | → ← | → ← |
| Volver atrás | B | B | B |
| Sección a la derecha / a la izquierda | 1 / 2 | R / L | R / L |
| Abrir el reproductor de música (si hay música) | mantener 1 | mantener R | mantener R |
| Cerrar: vídeo en pausa, luego música, luego WiiMC+ | Home | Home | Start |

Las secciones siguen los botones de arriba: Vídeo → Música → DVD (si está
activado) → Medios online → Opciones, y vuelta a empezar.

Un vídeo en pausa detrás del menú aparece en una barra abajo: el fotograma
donde te paraste, el título y el tiempo. Reproducir (o un clic en el
fotograma o en el título) lo reanuda, la X lo cierra.

## En la lista de Música

La lista de reproducción es la cola del reproductor de música: las
canciones marcadas ☑ ya están en ella, la que tiene ▶ está sonando.

| Qué haces | Wii Remote | Classic | GameCube |
|---|---|---|---|
| Añadir o quitar una canción | + (al soltarlo) | + | Y |
| Añadir todo el álbum (la carpeta) | mantener + ~1 s | mantener + | mantener Y |
| Vaciar la lista (pide confirmación; la canción en curso sigue) | − | − | X |
| Volver al reproductor | A en la canción con ▶, o mantener 1 | X, o mantener R | Z, o mantener R |
| Parar la música | Home | Home | Start |

La barra de abajo muestra portada, título, artista y tiempo, y con el
puntero: Reiniciar, Reproducir/Pausa, Siguiente, modo de reproducción
(Reproducción individual → Reproducción continua → Aleatorio → Repetir →
En orden), volumen y la línea de progreso. La portada o el título abren el
reproductor. Con una canción en red o una radio la barra también dice
"Cargando búfer 45%", "Reconectando..." o "Sin datos" cuando espera.

## En el reproductor de música

La pantalla con la portada a la izquierda y la cola a la derecha.

| Qué haces | Wii Remote | Classic | GameCube |
|---|---|---|---|
| Pausa / reanudar | A | A | A |
| Canción siguiente / anterior | 1 / 2 | R / L | R / L |
| Moverse por la canción | → ← | → ← | → ← |
| Mover el cursor en la cola | ↑ ↓ (mantenidos: más rápido) | ↑ ↓ | ↑ ↓ |
| Reproducir la canción bajo el cursor | ↑ ↓ y luego A | ↑ ↓ y luego A | ↑ ↓ y luego A |
| Menú de la canción: Mover / Quitar | mantener A en la canción | mantener A | mantener A |
| Volumen | + / − | + / − | — |
| Volver a la lista | B | B | B |
| Parar la música | Home | Home | Start |

Si el puntero está sobre una canción o un botón, A pulsa eso. Sin nada
sonando, Reproducir o Siguiente inician la lista desde la primera canción
(una al azar en Aleatorio).

## Durante un vídeo

| Qué haces | Wii Remote | Classic | GameCube |
|---|---|---|---|
| Pausa / reanudar | A | A | A |
| Volumen | + / − | + / − | Y / X |
| Moverse por el vídeo | → ← | → ← | → ← |
| Episodio siguiente / anterior | 1 / 2 | R / L | R / L |
| Cambiar subtítulos | ↑ | ↑ | ↑ |
| Cambiar pista de audio | ↓ | ↓ | ↓ |
| Volver al menú | B solo, o Home | B solo, o Home | Start |
| Ampliar / reducir la imagen | mantener B + flechas | mantener B + flechas | mantener Z + flechas |
| Dejar la barra siempre visible | mantener B + 1 | mantener B + R | B |

La barra del vídeo tiene: progreso (pulsa A donde quieras ir), volumen,
vídeo anterior y siguiente (apagados cuando no hay), atrás 10 s, pausa,
adelante 30 s. Los saltos se cambian en Opciones → Vídeo.

Con un DVD, 2 (L) abre el menú del disco.

## Moverse con las flechas

Derecha e Izquierda funcionan como el volumen, en los vídeos y en el
reproductor: una pulsación mueve 5 segundos; al mantenerlas el punto sigue
moviéndose y acelera; la barra muestra dónde llegarás y el salto ocurre al
soltar.

## Red: tu PC y los servidores multimedia

- **SMB (carpetas compartidas de Windows o de un NAS) y FTP:** Opciones →
  Red → Añadir SMB / Añadir FTP. La carpeta compartida aparece luego entre
  las fuentes de Vídeo y Música.
- **Los servidores multimedia DLNA / UPnP** (por ejemplo un NAS, Plex,
  MiniDLNA, un router) se encuentran solos y aparecen entre las fuentes.

## Radios y canales de TV por internet

- **Medios online** tiene una lista inicial (`onlinemedia.xml` en
  `apps/wiimcplus`, que puedes editar) y **Mis listas**.
- **Mis listas:** copia los archivos `.m3u`, `.m3u8` o `.pls` de radios y
  canales de TV en `apps/wiimcplus/lists` (la carpeta se cambia en
  Opciones → Medios en línea y radio → Carpeta de listas). Aparecen en
  Medios online → Mis listas sin reiniciar. Muchas webs de radios ofrecen
  un archivo así ("escuchar con un reproductor externo"); las listas de canales
  de TV también son archivos `.m3u`.
- Ya hay una lista de radios de anime y videojuegos.
- Una radio suena en la barra de la música, con el título de la canción
  cuando la emisora lo envía; + y − cambian el volumen. Una radio en varios
  servidores prueba sola el siguiente.
- Un canal de TV se abre como un vídeo. Opciones → Medios en línea y radio:
  Calidad de los canales (hasta 360p, 480p, 720p o la más baja), Saltar
  fotogramas (canales), Detener canales muy pesados (los canales que la Wii
  no puede mostrar bien, por ejemplo en 1080p, se detienen con un mensaje).

## Opciones útiles

- Opciones → Generales → Botón de encendido del mando: «Cierra WiiMC» o
  «Apaga el mando». Con la segunda la música sigue sonando; cualquier botón
  del mando lo vuelve a encender.
- Opciones → Música → Nombres de canciones: «Nombre del archivo» o «Título
  de la canción» (de las etiquetas).
- Opciones → Generales → Diagnóstico: déjalo en «Off». «Registros» sirve
  solo para enviar `wiimc_error_log.txt` (en `apps/wiimcplus`) cuando algo
  falla.

WiiMC+ 1.0.0 de Passha64, hecho con la ayuda de la IA.
