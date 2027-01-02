# Grupos del menú HOME: las reglas

[English](GROUPS.md)

Un grupo es **una forma de mirar HOME**: enseña solo lo que tú pones en él. No mueve, copia ni borra nada.
"Todo" es HOME entero, como siempre.

> Grupo y carpeta no son lo mismo. En una **carpeta** el juego se guarda: sale de HOME y está en un solo sitio.
> En un **grupo** el juego se etiqueta: sigue en HOME y puede estar en varios a la vez.

## Qué puede tener un grupo

| Regla | |
| --- | --- |
| Contenido | Juegos y apps, carpetas enteras, widgets y pines. |
| Cuántos | Hasta 8 grupos. Un juego puede estar en todos los que quieras. |
| Nombre | Hasta 24 letras. Si se repite (o si es "Todo"), al segundo se le añade un número: "Acción 2". |
| "Todo" | Siempre existe, va primero y no se puede cambiar ni borrar. |
| Sin grupos | Si no has creado ninguno, HOME no cambia: ni nombre abajo, ni filas nuevas en las opciones. |
| De quién son | De la consola, no de cada usuario. |

## Crearlos y ordenarlos

Pulsa **+** en HOME y elige **Grupos** (o **Ocultas**): se abre **Organizar HOME**.

| Regla | |
| --- | --- |
| A la izquierda | Tus grupos y tus carpetas, con cuántas cosas tiene cada uno; *Nuevo grupo* y *Nueva carpeta*; y *Ocultas*. **L** y **R** pasan de uno a otro. |
| Lo que va dentro | Marca o desmarca cada carátula con **A**. |
| Nombre, icono y borrar | **X**, o el botón *Nombre e icono*. |
| Cambiar el orden | **Y** y luego arriba o abajo; **A** para dejarlo. Es el orden de la barra y de L y R. |
| Ocultas | Lo que marques no sale en HOME en esa vista. Se aplica al cerrar la ventana. |

## Cambiar de grupo

| Regla | |
| --- | --- |
| Con mando | **R** pasa al siguiente y **L** al anterior. Después del último viene "Todo". |
| Tocando | Cualquier nombre de la barra de abajo, o la L y la R de los lados. |
| Mantenidos | **L** abre el aspecto del juego y **R** los ajustes rápidos. R + A sigue siendo de Atmosphère. |
| Sin grupos | Un toque a L o R abre lo mismo que al mantenerlos. |
| Grupos vacíos | Se saltan, y no salen en la barra. |
| El selector | Se queda en el mismo juego si también está en el grupo nuevo; si no, en su carpeta; si no, en el primero. |
| Cuándo no cambia | Con una carpeta abierta, un juego en la mano, moviendo páginas o con una ventana encima. |

## Vistas, orden y tamaño

| Regla | |
| --- | --- |
| Vistas | Los grupos son los mismos en cuadrícula, una fila y estantería. |
| Mi orden | Cada grupo tiene el suyo, el mismo en las tres vistas. Lo nuevo va al final. |
| A-Z y recientes | Es un ajuste general: vale para "Todo" y para los grupos. |
| Mover | Lo que mueves ocupa el lugar de aquello donde lo sueltas y el resto se recoloca, sin huecos. Si estabas en A-Z o recientes, pasa a "Mi orden". |
| Páginas | Un grupo no tiene páginas propias: no se añaden, mueven, rellenan ni borran. |
| Tamaño, carátula y cartucho | Son del juego: si los cambias en un grupo, cambian en todas partes. |

## Carpetas

| Regla | |
| --- | --- |
| Un juego que está en una carpeta | En el grupo se ve suelto. En "Todo" sigue dentro de su carpeta. |
| La carpeta entera | Se puede añadir y se abre igual. |
| Meter o sacar juegos de una carpeta | En **Organizar HOME**, en la carpeta (o **Juegos**, en sus opciones): márcalos o desmárcalos. También arrastrando, solo desde "Todo": en un grupo, soltar un juego sobre una carpeta solo cambia el orden. |
| Un juego de otra carpeta | Dice en cuál está. Al marcarlo, se mueve a esta. Al desmarcarlo, va a HOME, o a la carpeta de la que lo acabas de traer. Se aplica al cerrar la ventana. |

## Ocultar

| Regla | |
| --- | --- |
| Quitarlo de una vista | Solo afecta a "Todo". En sus grupos se sigue viendo. |
| Widgets | En una fila solo salen los que esa vista puede mostrar. |
| Widgets de "reciente" y "al azar" | Miran toda la consola, no solo el grupo. |

## Lo que se crea y lo que se borra

| Regla | |
| --- | --- |
| Crear una carpeta, un widget o un pin dentro de un grupo | Entra en ese grupo, y también aparece en "Todo". |
| Instalar un juego | Aparece en "Todo". No entra solo en ningún grupo. |
| Desinstalar un juego | Deja de verse. Si lo reinstalas, vuelve a sus grupos. |
| Borrar una carpeta o un widget | Sale de todos los grupos. |
| Borrar un grupo | Sus juegos siguen en HOME. |
| El grupo que ves se queda vacío o lo borras | Vuelves a "Todo". |

## Al volver

| Regla | |
| --- | --- |
| De un juego | Al mismo grupo. |
| Al encender la consola | A "Todo". |

## Para quien toque el código

- El código está en [WiiUMenuAppGroups.cpp](../projects/menu/src/core/WiiUMenuAppGroups.cpp). Se guarda en `config/SwitchU/settings.json`, en `groups`: nombre, icono e identificadores, en su orden. La ventana está en [LibraryScreen.cpp](../projects/menu/src/settings/LibraryScreen.cpp).
- `buildRootFolderModel()` es el único sitio que decide qué se ve. Mientras hay un grupo en pantalla, **`m_model` no es el orden de HOME**: nada debe escribir `m_layoutSlots` a partir de él.
- Lo que se borra para siempre llama a `leaveGroups()`. Lo que se crea desde HOME llama a `joinShownGroup()`.
- Los números de carpetas y widgets se reutilizan: `pruneGroups()` quita al arrancar los que ya no existen, para que uno nuevo no aparezca en un grupo donde nadie lo puso.
- Si un cambio llega con una ventana encima, `m_groupsDirty` lo anota y `settleGroups()` lo enseña al cerrarla.
- El grupo en pantalla forma parte de la huella de la imagen de salida (`leaveLayoutFingerprint`): si cambia, la imagen guardada no se usa.
