![SwitchU LilyPad](https://raw.githubusercontent.com/cristowo/SwitchU-LilyPad/v2.6.0/screenshots/banner.jpg)

Your covers framed the way you like, folders filled in one go, and a background as strong or as faint as you want. Coming from an earlier version? Extract over it: your settings, order and themes are kept. *(En español, al final.)*

### New in 2.6

- **Frame each cover**: move it and zoom, as you already could with the background. The button with the arrows, beside each cover in the options of a game (**X**) or of a folder; **L** and **R** go from tall to wide and square. It looks the same on HOME, on the boxes and on the cartridges, and the whole picture is kept: *Reset* brings it back.
- **Fill a folder in one go**: **Games**, in its options, or **+ → Groups**, which now has your folders too. Tick all the games you want. One that is in another folder says so, and moves here if you tick it. New folders are made there as well.
- **How strong the background is**, for the grid, the row, the shelves and the folders, each with its own. In **Customize → Backgrounds and covers**. Saved styles keep it.

### Fixed

- **YouTube**: a song that was already playing is not asked for again after a long pause, on *Previous*, on repeat or after waking the console. Before, YouTube could refuse it.
- **SwitchU Manager**: if you turn SwitchU off and then copy a new version over it, the Manager sorts it out by itself. Before, it got stuck.
- **Error 0x4D59** when opening games or homebrew, on consoles with many sysmodules: one of its causes is gone, as the menu no longer keeps the time service open.
- **Backgrounds, logos and icons** are read from the SD card in large pieces, so they load sooner.

### Thanks

To **[bshurikan](https://github.com/bshurikan)** and **[PoloNX](https://github.com/PoloNX)**: framing the covers and choosing the games from the folder are ideas of the current [SwitchU](https://github.com/PoloNX/SwitchU), made here in our own way, and the fixes of the time service and of the Manager follow theirs ([4739963](https://github.com/PoloNX/SwitchU/commit/4739963), [53a9c15](https://github.com/PoloNX/SwitchU/commit/53a9c15)).

### Since 2.5

| Into its background | The others move away | Its logo goes to the middle |
| --- | --- | --- |
| ![A game opens into its background](https://raw.githubusercontent.com/cristowo/SwitchU-LilyPad/v2.6.0/screenshots/start-scene.webp) | ![Only the chosen game is left](https://raw.githubusercontent.com/cristowo/SwitchU-LilyPad/v2.6.0/screenshots/start-apart.webp) | ![The logo on HOME goes to the middle](https://raw.githubusercontent.com/cristowo/SwitchU-LilyPad/v2.6.0/screenshots/start-logo.webp) |

More ways to start a game, every picture from SteamGridDB in one go, the SD card on your PC over USB, and a HOME that comes back sooner. [All of it, in the notes of 2.5.1](https://github.com/cristowo/SwitchU-LilyPad/releases/tag/v2.5.1).

Do you make homebrew? [How it was made faster, and what did not work](https://github.com/cristowo/SwitchU-LilyPad/blob/master/docs/PERFORMANCE.md).

### Install

1. Download `SwitchU-LilyPad.zip` and extract it to the root of the SD card (merge `atmosphere`, `switch` and `config`).
2. Reboot into Atmosphère. Use emuMMC.

**Do you want Spotify?** (optional, needs Premium) **[⬇ Download Switify-LilyPad.zip](https://github.com/cristowo/Switify/releases/latest/download/Switify-LilyPad.zip)**, extract it the same way and reboot. Then, **Settings → Music → Sign in to Spotify**. If you already used Spotify here, your session is kept. [More, and what to do if the code doesn't work](https://github.com/cristowo/SwitchU-LilyPad#-add-spotify).

- Tested on 22.5.0 with Atmosphère 1.11.2. If something goes wrong, **[this is what to do](https://github.com/cristowo/SwitchU-LilyPad#-if-something-goes-wrong)**.
- `LilyPad-icons.zip` has only the icons: copy the `lilypad` folder to `sdmc:/switch/SwitchU/icons/`.

<details>
<summary><b>Español</b></summary>

Tus carátulas encuadradas a tu gusto, las carpetas llenas de una vez y un fondo tan fuerte o tan suave como quieras. Si ya tenías una versión anterior, extrae encima: tus ajustes, tu orden y tus temas se quedan como están.

### Nuevo en la 2.6

- **Encuadra cada carátula**: muévela y acércala, como ya podías hacer con el fondo. Es el botón de las flechas, junto a cada carátula en las opciones de un juego (**X**) o de una carpeta; con **L** y **R** pasas de la vertical a la horizontal y a la cuadrada. Se ve igual en HOME, en las cajas y en los cartuchos, y la imagen entera se conserva: *Restablecer* la trae de vuelta.
- **Llena una carpeta de una vez**: **Juegos**, en sus opciones, o **+ → Grupos**, donde ahora también están tus carpetas. Marca todos los juegos que quieras. El que está en otra carpeta lo dice, y se mueve a esta si lo marcas. Ahí también se crean carpetas nuevas.
- **La fuerza del fondo**, para la cuadrícula, la fila, la estantería y las carpetas, cada una con la suya. En **Personalizar → Fondos y carátulas**. Los estilos guardados la recuerdan.

### Arreglado

- **YouTube**: una canción que ya sonaba no se vuelve a pedir tras una pausa larga, con *Anterior*, en repetición o al despertar la consola. Antes, YouTube podía rechazarla.
- **SwitchU Manager**: si desactivas SwitchU y luego copias encima una versión nueva, el Manager lo resuelve solo. Antes se quedaba bloqueado.
- **Error 0x4D59** al abrir juegos o homebrew, en consolas con muchos sysmodules: desaparece una de sus causas, porque el menú ya no deja abierto el servicio de la hora.
- **Los fondos, los logos y los iconos** se leen de la SD en trozos grandes, así que cargan antes.

### Gracias

A **[bshurikan](https://github.com/bshurikan)** y **[PoloNX](https://github.com/PoloNX)**: encuadrar las carátulas y elegir los juegos desde la carpeta son ideas del [SwitchU](https://github.com/PoloNX/SwitchU) actual, hechas aquí a nuestra manera, y los arreglos de la hora y del Manager siguen los suyos ([4739963](https://github.com/PoloNX/SwitchU/commit/4739963), [53a9c15](https://github.com/PoloNX/SwitchU/commit/53a9c15)).

### Desde la 2.5

Más formas de iniciar un juego, todas las imágenes de SteamGridDB de una vez, la SD en tu PC por USB y un HOME que vuelve antes. [Todo, en las notas de la 2.5.1](https://github.com/cristowo/SwitchU-LilyPad/releases/tag/v2.5.1).

¿Haces homebrew? [Cómo se hizo más rápido, y lo que no funcionó](https://github.com/cristowo/SwitchU-LilyPad/blob/master/docs/RENDIMIENTO.md).

### Instalar

1. Descarga `SwitchU-LilyPad.zip` y extráelo en la raíz de la SD (combina `atmosphere`, `switch` y `config`).
2. Reinicia en Atmosphère. Usa emuMMC.

**¿Quieres Spotify?** (opcional, necesita Premium) **[⬇ Descargar Switify-LilyPad.zip](https://github.com/cristowo/Switify/releases/latest/download/Switify-LilyPad.zip)**, extráelo igual y reinicia. Después, **Ajustes → Música → Iniciar sesión en Spotify**. Si ya usabas Spotify aquí, tu sesión se conserva. [Más, y qué hacer si el código no funciona](https://github.com/cristowo/SwitchU-LilyPad/blob/master/README.es.md#-añadir-spotify).

- Probado en la 22.5.0 con Atmosphère 1.11.2. Si algo falla, **[aquí está qué hacer](https://github.com/cristowo/SwitchU-LilyPad/blob/master/README.es.md#-si-algo-falla)**.
- `LilyPad-icons.zip` trae solo los iconos: copia la carpeta `lilypad` en `sdmc:/switch/SwitchU/icons/`.

</details>

Made by [cristowo](https://github.com/cristowo) with Claude Code, on [SwitchU](https://github.com/PoloNX/SwitchU) by PoloNX and contributors, with parts of HomeNX and CardsNX (ad3333m), Switube (dl3g0) and NXtify (noesio582). GPL-3.0.
