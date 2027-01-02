![SwitchU LilyPad](https://raw.githubusercontent.com/cristowo/SwitchU-LilyPad/v2.5.1/screenshots/banner.jpg)

New ways for a game to start, every picture in one go, the SD card over USB, and a HOME that comes back sooner. Coming from an earlier version? Extract over it: your settings, order and themes are kept. *(En español, al final.)*

| Into its background | The others move away | Its logo goes to the middle |
| --- | --- | --- |
| ![A game opens into its background](https://raw.githubusercontent.com/cristowo/SwitchU-LilyPad/v2.5.1/screenshots/start-scene.webp) | ![Only the chosen game is left](https://raw.githubusercontent.com/cristowo/SwitchU-LilyPad/v2.5.1/screenshots/start-apart.webp) | ![The logo on HOME goes to the middle](https://raw.githubusercontent.com/cristowo/SwitchU-LilyPad/v2.5.1/screenshots/start-logo.webp) |

### In 2.5.1

- **Each saved style keeps its animations** too, and how the screen closes. Those you already had take the ones you have now: to change them, save the style again with the same name.
- **With the background already on HOME**, the animations of the logo and the rest come up equally often. Before, only those of the logo did.

### New in 2.5

- **More ways to start a game**, for cartridges, boxes, discs and now plain icons and covers too. They have their own section, **Customize → When a game starts**, which plays each one with one of your games as you go over it. Tick several and they take turns. If HOME already shows the background of the game, its logo can go to the middle.
- **Every picture in one go**, from SteamGridDB: tick covers, backgrounds or logos, and it counts what is missing and downloads only that. Nothing you have is deleted, and if you stop it, it goes on from there. In **Customize → Backgrounds and covers → Download**.
- **The SD card on your PC, over USB**: *USB connection* in the quick settings, and plug the cable in. It takes the place of *Album*, which is still on HOME.
- **Storage**: what your games and each folder in `switch` take, and several games deleted at once.
- **Music** and **Power**, tidied up: a table with what plays on HOME, when locked and with the screen off; and auto-sleep for handheld and TV, side by side.
- **Backgrounds** in the grid, the row, the shelves or the folders: you choose where, in one place.
- **The shops** are now inside *Themes* and *Icons*.

| The animations, with preview | Every picture at once |
| --- | --- |
| ![Choosing the animations of cartridges, with a preview](https://raw.githubusercontent.com/cristowo/SwitchU-LilyPad/v2.5.1/screenshots/start-options.jpg) | ![What to download, with what is missing](https://raw.githubusercontent.com/cristowo/SwitchU-LilyPad/v2.5.1/screenshots/artwork-download.jpg) |

| USB connection | The space, at a glance |
| --- | --- |
| ![Quick settings, with the USB connection on](https://raw.githubusercontent.com/cristowo/SwitchU-LilyPad/v2.5.1/screenshots/quick-settings.jpg) | ![What takes the space of the SD card](https://raw.githubusercontent.com/cristowo/SwitchU-LilyPad/v2.5.1/screenshots/storage.jpg) |

### Faster and fixed

- **Back to HOME from a game**: its first picture comes up 0.2 to 0.6 s after the menu starts (about 1 s after pressing HOME, on our console), and the covers you left are already there.
- **Covers, icons and backgrounds** are kept ready to draw, and covers and backgrounds use a quarter of the memory. The first time, the menu prepares them while you do nothing.
- **Changing view** no longer gets stuck.
- **The preview of a cartridge** is the same one you then see on HOME.

Do you make homebrew? [How it was done, and what did not work](https://github.com/cristowo/SwitchU-LilyPad/blob/master/docs/PERFORMANCE.md).

### Install

1. Download `SwitchU-LilyPad.zip` and extract it to the root of the SD card (merge `atmosphere`, `switch` and `config`).
2. Reboot into Atmosphère. Use emuMMC.

**Do you want Spotify?** (optional, needs Premium) **[⬇ Download Switify-LilyPad.zip](https://github.com/cristowo/Switify/releases/latest/download/Switify-LilyPad.zip)**, extract it the same way and reboot. Then, **Settings → Music → Sign in to Spotify**. If you already used Spotify here, your session is kept. [More, and what to do if the code doesn't work](https://github.com/cristowo/SwitchU-LilyPad#-add-spotify).

- Tested on 22.5.0 with Atmosphère 1.11.2. If something goes wrong, **[this is what to do](https://github.com/cristowo/SwitchU-LilyPad#-if-something-goes-wrong)**.
- `LilyPad-icons.zip` has only the icons: copy the `lilypad` folder to `sdmc:/switch/SwitchU/icons/`.

<details>
<summary><b>Español</b></summary>

Más formas de iniciar un juego, todas las imágenes de una vez, la SD por USB y un HOME que vuelve antes. Si ya tenías una versión anterior, extrae encima: tus ajustes, tu orden y tus temas se quedan como están.

### En la 2.5.1

- **Cada estilo guardado recuerda también sus animaciones**, y cómo se cierra la pantalla. Los que ya tenías toman las que usas ahora: para cambiarlas, guarda el estilo otra vez con el mismo nombre.
- **Con el fondo ya puesto en HOME**, las animaciones del logo y las demás salen por igual. Antes solo salían las del logo.

### Nuevo en la 2.5

- **Más formas de iniciar un juego**, para cartuchos, cajas, discos y ahora también iconos y carátulas planas. Tienen su propia sección, **Personalizar → Al iniciar un juego**, que reproduce cada una con un juego tuyo al pasar por ella. Marca varias y se turnan. Si HOME ya muestra el fondo del juego, su logo puede ir al centro.
- **Todas las imágenes de una vez**, de SteamGridDB: marca carátulas, fondos o logos, y cuenta lo que falta y baja solo eso. No se borra nada de lo que tienes y, si lo paras, sigue desde ahí. En **Personalizar → Fondos y carátulas → Descargar**.
- **La SD en tu PC, por USB**: *Conexión USB* en los ajustes rápidos, y conecta el cable. Ocupa el lugar de *Álbum*, que sigue en HOME.
- **Almacenamiento**: lo que pesan tus juegos y cada carpeta de `switch`, y varios juegos borrados a la vez.
- **Música** y **Energía**, ordenadas: una tabla con lo que suena en HOME, en el bloqueo y con la pantalla apagada; y el reposo automático en portátil y en el televisor, lado a lado.
- **Los fondos** en la cuadrícula, la fila, la estantería o las carpetas: eliges dónde, en un solo sitio.
- **Las tiendas** están ahora dentro de *Temas* y de *Iconos*.

| Las animaciones, con vista previa | Todas las imágenes de una vez |
| --- | --- |
| ![Elegir las animaciones de los cartuchos, con vista previa](https://raw.githubusercontent.com/cristowo/SwitchU-LilyPad/v2.5.1/screenshots/start-options.jpg) | ![Qué descargar, con lo que falta](https://raw.githubusercontent.com/cristowo/SwitchU-LilyPad/v2.5.1/screenshots/artwork-download.jpg) |

| Conexión USB | El espacio, de un vistazo |
| --- | --- |
| ![Ajustes rápidos, con la conexión USB encendida](https://raw.githubusercontent.com/cristowo/SwitchU-LilyPad/v2.5.1/screenshots/quick-settings.jpg) | ![Lo que ocupa el espacio de la tarjeta](https://raw.githubusercontent.com/cristowo/SwitchU-LilyPad/v2.5.1/screenshots/storage.jpg) |

### Más rápido y arreglado

- **Al volver a HOME desde un juego**, la primera imagen sale de 0,2 a 0,6 s después de arrancar el menú (cerca de 1 s desde que pulsas HOME, en nuestra consola), y las carátulas que dejaste ya están ahí.
- **Las carátulas, los iconos y los fondos** se guardan listos para dibujar, y las carátulas y los fondos ocupan la cuarta parte de la memoria. La primera vez, el menú los prepara mientras no haces nada.
- **Cambiar de vista** ya no se queda pegado.
- **La vista previa de un cartucho** es la misma que después ves en HOME.

¿Haces homebrew? [Cómo se hizo, y lo que no funcionó](https://github.com/cristowo/SwitchU-LilyPad/blob/master/docs/RENDIMIENTO.md).

### Instalar

1. Descarga `SwitchU-LilyPad.zip` y extráelo en la raíz de la SD (combina `atmosphere`, `switch` y `config`).
2. Reinicia en Atmosphère. Usa emuMMC.

**¿Quieres Spotify?** (opcional, necesita Premium) **[⬇ Descargar Switify-LilyPad.zip](https://github.com/cristowo/Switify/releases/latest/download/Switify-LilyPad.zip)**, extráelo igual y reinicia. Después, **Ajustes → Música → Iniciar sesión en Spotify**. Si ya usabas Spotify aquí, tu sesión se conserva. [Más, y qué hacer si el código no funciona](https://github.com/cristowo/SwitchU-LilyPad/blob/master/README.es.md#-añadir-spotify).

- Probado en la 22.5.0 con Atmosphère 1.11.2. Si algo falla, **[aquí está qué hacer](https://github.com/cristowo/SwitchU-LilyPad/blob/master/README.es.md#-si-algo-falla)**.
- `LilyPad-icons.zip` trae solo los iconos: copia la carpeta `lilypad` en `sdmc:/switch/SwitchU/icons/`.

</details>

Made by [cristowo](https://github.com/cristowo) with Claude Code, on [SwitchU](https://github.com/PoloNX/SwitchU) by PoloNX and contributors, with parts of HomeNX and CardsNX (ad3333m), Switube (dl3g0) and NXtify (noesio582). GPL-3.0.
