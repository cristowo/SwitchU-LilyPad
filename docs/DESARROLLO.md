# Para quien quiera ayudar

[English](DEVELOPMENT.md)

Dónde está cada cosa, cómo probar un cambio y cómo leer lo que dice la consola. Para compilar, mira el [README](../README.es.md#-instalar).

## Cómo está hecho

| Pieza | Qué es | Carpeta |
| --- | --- | --- |
| **menu** | Lo que ves. Arranca al pulsar HOME y se cierra cuando empieza un juego. | `projects/menu` |
| **daemon** | Ocupa el sitio de HOME (`0100000000001000`) y siempre está ahí: abre los juegos, escucha el botón HOME y abre el menú. | `projects/daemon` |
| **common** | Cómo se hablan esos dos. | `projects/common` |
| **manager** | El `.nro` que activa, desactiva y actualiza SwitchU. | `projects/manager` |
| **music** | El servicio de YouTube Music. | `projects/music`, `projects/media` |
| **mtp** | La tarjeta SD en un ordenador por USB. Usa haze, de Atmosphère. | `projects/mtp`, `lib/haze` |
| **nxui** | La biblioteca que dibuja: texto, imágenes, animaciones, táctil. | `lib/nxui` |

El daemon tiene poca memoria y no puede fallar: si se cierra, se cierra HOME. Todo lo que pueda ir en el menú va en el menú.

Dentro de `projects/menu/src`:

| Carpeta | Qué hay |
| --- | --- |
| `core` | La aplicación (`WiiUMenuApp*.cpp`), los ajustes, las carpetas, los grupos y los widgets. |
| `launcher` | La lista de juegos, abrirlos y sus carátulas. |
| `widgets` | Lo que se dibuja: casillas, cartuchos, cajas, fondos, ajustes rápidos. |
| `settings` | Las ventanas de ajustes y de personalizar. |
| `steamgriddb`, `themeshop`, `icons` | Ilustraciones, temas y packs de iconos. |

Los textos están en `romfs/i18n`, un archivo por cada uno de los 13 idiomas. Uno nuevo va en todos.

## Pruebas

Corren en el ordenador, en unos segundos, sin consola ni devkitPro:

```bash
sudo apt install g++ zlib1g-dev nlohmann-json3-dev   # Debian, Ubuntu o WSL
sh tests/run.sh                                      # todas
sh tests/run.sh bc7 cover_store                      # solo estas
```

Cada una es un archivo con `assert`, sin ninguna biblioteca de pruebas. Para poder probar algo, pon su lógica en un `.hpp` que no incluya
`switch.h`: muchos ya lo dicen al principio.

## Probarlo en la consola

Usa emuMMC y guarda una copia de lo que reemplaces. Después de `xmake install -o sd_out`:

| Cambiaste | Copia |
| --- | --- |
| El menú | `switch/SwitchU/bin/menu/main` |
| Un texto | `switch/SwitchU/i18n` |
| El daemon | `atmosphere/contents/0100000000001000/exefs.nsp` |

Reinicia después de copiar. Si HOME no aparece, [así se vuelve atrás](../README.es.md#-si-algo-falla).

## Leer los registros

Están en `config/SwitchU`. `menu.log` es el último; los anteriores llevan la fecha en el nombre.

| Busca | Dice |
| --- | --- |
| `=== log end ===` al final | El menú se cerró bien. Si falta, se cerró solo. |
| `[first-frame]`, `[leave]` | La vuelta de un juego, paso a paso. |
| `[frame] slow` | Un fotograma lento y qué lo causó. Solo con un archivo vacío llamado `frame_log` en `config/SwitchU`. |
| `[covers]`, `[icons]`, `[steamgriddb-ui]` | Carátulas, iconos y fondos. |
| `[layout-prefetch]` | Cambiar de vista. |
| `[ytmusic]`, `[switify]` | Música. |
| `[shutdown]` | Lo que espera el menú antes de que empiece un juego. |

## Qué hay en `config/SwitchU`

| Archivo | Qué es | ¿Se puede borrar? |
| --- | --- | --- |
| `settings.json` | Tus ajustes. **Puede llevar tu clave de SteamGridDB y tu ubicación: no lo compartas.** | Los pierdes |
| `lock_password` | La contraseña de la pantalla de bloqueo. **Tampoco la compartas.** | Te quedas sin contraseña |
| `layout.json`, `folders.json` | El orden y las carpetas. | Los pierdes |
| `steamgriddb`, `themes`, `wallpapers`, `widgets` | Lo que elegiste o descargaste. | Lo pierdes |
| `covers`, `cache` | Copias hechas para ir más rápido. | Sí: se hacen de nuevo |
| `leave_frame.bin` | La última imagen de HOME. | Sí |

Si una imagen se ve mal, lo primero es borrar `covers` y `cache` con la consola apagada.

## Antes de enviar un cambio

- Pequeño y de una sola cosa. Si se ve, con una foto.
- `sh tests/run.sh` sin ningún `FAIL`, y probado en una consola: di con qué firmware y qué Atmosphère.
- Nada de Nintendo ni de otras personas: sonidos, carátulas, logos o temas sin licencia.
- Ni claves, ni `settings.json`, ni registros con el nombre de tu cuenta.
- En el hilo que dibuja, no leas la tarjeta. [Por qué](RENDIMIENTO.md).
