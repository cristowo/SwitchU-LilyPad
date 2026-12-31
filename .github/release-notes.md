![SwitchU LilyPad](https://raw.githubusercontent.com/cristowo/SwitchU-LilyPad/master/screenshots/banner.jpg)

A new music player, a sleep timer, and Spotify with one download instead of three. Coming from an earlier version? Extract over it: your settings, order and themes are kept. *(En español, al final.)*

### New

- **The music player, tidied up.** The song on one side and the list on the other, with the picture of each song, playlist and album, a search field, and what is inside each page.
- **Sleep timer.** Press **L3** in the player, or touch the moon: 15, 30, 45 or 60 minutes, or when the song ends. The music fades out and, if you want, the console goes to sleep.
- **Sign in to Spotify from HOME**, with a QR or a code on your phone. It needs [our Switify](https://github.com/cristowo/Switify/releases/latest/download/Switify-LilyPad.zip), and **you no longer need the original one**.
- **ZL + right stick is the volume** also when the record is not in 3D, in the player and on the lock screen.

### Fixed

- **"Couldn't connect to server" in Spotify**: its service ran out of memory for new connections. Update [our Switify](https://github.com/cristowo/Switify/releases/latest/download/Switify-LilyPad.zip) too.
- **The Spotify error stayed on screen** after restarting it from Settings, even when it was working again.
- **Some YouTube songs were refused** and the music stopped. Now it tries again by itself.

### Install

1. Download `SwitchU-LilyPad.zip` and extract it to the root of the SD card (merge `atmosphere`, `switch` and `config`).
2. Reboot into Atmosphère. Use emuMMC.

**Do you want Spotify?** (optional, needs Premium) **[⬇ Download Switify-LilyPad.zip](https://github.com/cristowo/Switify/releases/latest/download/Switify-LilyPad.zip)**, extract it the same way and reboot. Then, **Settings → Music → Sign in to Spotify**. If you already used Spotify here, your session is kept. [More, and what to do if the code doesn't work](https://github.com/cristowo/SwitchU-LilyPad#-add-spotify).

- Tested on 22.5.0 with Atmosphère 1.11.2. If something goes wrong, **[this is what to do](https://github.com/cristowo/SwitchU-LilyPad#-if-something-goes-wrong)**.
- `LilyPad-icons.zip` has only the icons: copy the `lilypad` folder to `sdmc:/switch/SwitchU/icons/`.

<details>
<summary><b>Español</b></summary>

Un reproductor nuevo, un temporizador, y Spotify con una sola descarga en vez de tres. Si ya tenías una versión anterior, extrae encima: tus ajustes, tu orden y tus temas se quedan como están.

### Nuevo

- **El reproductor de música, ordenado.** La canción a un lado y la lista al otro, con la imagen de cada canción, playlist y álbum, un campo para buscar y qué hay dentro de cada página.
- **Temporizador.** Pulsa **L3** en el reproductor, o toca la luna: 15, 30, 45 o 60 minutos, o al terminar la canción. La música baja poco a poco y, si quieres, la consola se suspende.
- **Inicia sesión en Spotify desde HOME**, con un QR o un código en el móvil. Necesita [nuestro Switify](https://github.com/cristowo/Switify/releases/latest/download/Switify-LilyPad.zip), y **ya no hace falta el original**.
- **ZL + stick derecho es el volumen** también cuando el disco no está en 3D, en el reproductor y en el bloqueo.

### Arreglado

- **«Couldn't connect to server» en Spotify**: su servicio se quedaba sin memoria para conexiones nuevas. Actualiza también [nuestro Switify](https://github.com/cristowo/Switify/releases/latest/download/Switify-LilyPad.zip).
- **El error de Spotify seguía en pantalla** después de reiniciarlo desde los ajustes, aunque ya funcionara.
- **Algunas canciones de YouTube se rechazaban** y la música se paraba. Ahora lo vuelve a intentar solo.

### Instalar

1. Descarga `SwitchU-LilyPad.zip` y extráelo en la raíz de la SD (combina `atmosphere`, `switch` y `config`).
2. Reinicia en Atmosphère. Usa emuMMC.

**¿Quieres Spotify?** (opcional, necesita Premium) **[⬇ Descargar Switify-LilyPad.zip](https://github.com/cristowo/Switify/releases/latest/download/Switify-LilyPad.zip)**, extráelo igual y reinicia. Después, **Ajustes → Música → Iniciar sesión en Spotify**. Si ya usabas Spotify aquí, tu sesión se conserva. [Más, y qué hacer si el código no funciona](https://github.com/cristowo/SwitchU-LilyPad/blob/master/README.es.md#-añadir-spotify).

- Probado en la 22.5.0 con Atmosphère 1.11.2. Si algo falla, **[aquí está qué hacer](https://github.com/cristowo/SwitchU-LilyPad/blob/master/README.es.md#-si-algo-falla)**.
- `LilyPad-icons.zip` trae solo los iconos: copia la carpeta `lilypad` en `sdmc:/switch/SwitchU/icons/`.

</details>

Made by [cristowo](https://github.com/cristowo) with Claude Code, on [SwitchU](https://github.com/PoloNX/SwitchU) by PoloNX and contributors, with parts of HomeNX and CardsNX (ad3333m), Switube (dl3g0) and NXtify (noesio582). GPL-3.0.
