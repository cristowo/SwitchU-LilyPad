# Cómo hacer rápido un menú HOME

[English](PERFORMANCE.md)

Lo que aprendimos haciendo que este menú vuelva rápido de un juego y no dé tirones, por si le sirve a quien haga un menú HOME, un lanzador o
cualquier homebrew con muchas imágenes. Cada apartado cuenta el problema, qué hicimos y en qué archivo está. El código es GPLv3: toma lo que necesites.

## Qué se ganó

En una consola, con unos 150 títulos y la tarjeta casi llena. En la tuya saldrán otros números: lo que importa es la diferencia.

| | Antes | Ahora |
| --- | --- | --- |
| Primera imagen de HOME al volver de un juego, desde que arranca el menú | 1,02–1,03 s | 0,2–0,6 s |
| Los iconos del menú (unos 30) | 380–700 ms | 80–150 ms |
| Las carátulas de la pantalla que dejaste | de una en una | 30–180 ms, todas juntas |
| El fondo de un juego, descodificado | 128–200 ms | ~35 ms (hasta 300 al arrancar) |
| Cambiar de vista | hasta 0,7 s de espera | 0,12 s de espera como mucho |

La última fila es el límite puesto en el código, no una medición. Las demás salen de `menu.log`.

El menú no arranca al pulsar HOME: antes, el juego suelta la pantalla y el sistema lo abre, y eso suele llevar de 0,7 a 1 s (a veces, 3). Contando
desde el botón, la imagen suele salir en 1–1,2 s y el menú está completo a los 2 s. Para medirlo se cruzan `daemon.log` y `menu.log` por su `tick_ms`.

## Por qué cuesta

El menú **empieza de cero** cada vez que pulsas HOME: se cierra mientras hay un juego abierto, para dejarle la memoria. Nada de lo que tenía
cargado sigue ahí, y todo sale de la tarjeta SD.

Y la tarjeta SD es **una sola cola**. El menú tiene una única sesión de archivos (`__nx_fs_num_sessions = 1`): dos hilos que leen no leen a
la vez, se turnan. Leer menos, y en orden, ayuda más que añadir hilos.

## 1. Guarda el resultado, no la imagen

Lo caro es abrir un PNG o un JPEG, descodificarlo, escalarlo y teñirlo. Se hace una vez y se guarda lo que sale.

| Qué | Cómo se guarda | Dónde |
| --- | --- | --- |
| Carátulas y fondos | **BC7**, que la GPU lee tal cual | [`Bc7.hpp`](../projects/menu/src/launcher/Bc7.hpp), [`CoverStore`](../projects/menu/src/launcher/CoverStore.hpp) |
| Iconos | Píxeles comprimidos con zlib | [`ReadyIcons`](../projects/menu/src/icons/ReadyIcons.hpp) |

- **BC7 ocupa la cuarta parte** que RGBA8, en la tarjeta y en la memoria de la GPU. No hay que descomprimir nada: leer y subir.
- **Para los iconos no.** BC7 estropea los bordes finos sobre transparencia, y un icono plano ocupa menos con zlib. Prueba con cada tipo de imagen.
- El ancho y el alto deben ser **múltiplos de 4**. Aquí se recortan hasta 3 píxeles del borde.
- Comprimir cuesta de 0,1 a 0,5 s por imagen. Se hace **después**, cuando nadie está tocando nada.

## 2. Un archivo en vez de treinta

Abrir un archivo cuesta casi lo mismo que leer uno pequeño. Todas las carátulas van además en un solo archivo (`covers/all.bc7`) y los iconos
en otro (`cache/icons.bin`). Al salir, el menú también apunta qué carátulas había en pantalla: al volver lee **esas primero**, y luego el resto.

Tres reglas para que esto no se rompa:

- **Escribe aparte y luego renombra.** Si se corta la luz, el archivo bueno sigue ahí.
- **Guarda con él de qué se hizo** (una marca de los archivos originales). Si cambia una imagen, la marca no coincide y se hace de nuevo.
- **No te fíes nunca del archivo.** Cortado, de otra versión o ajeno: se ignora y la imagen se descodifica como siempre.

Cuidado con usar la fecha en la marca: en esta consola, la fecha del mismo archivo salía distinta al volver de un juego. El tamaño es más seguro.

## 3. Preguntar si existe un archivo también es leer

Buscar los iconos de una ventana se llevaba 80 ms de un fotograma, sin abrir ni uno. Por eso:

- Las respuestas se guardan en memoria, también el «no está».
- Las que hacen falta al empezar se guardan en un archivo (`cache/posters.txt`) y se **comprueban después**, de fondo.
- En el hilo que dibuja, nada de `exists()`, `stat()` ni abrir archivos.

## 4. Hilos: quién va primero

[`ThreadPool.hpp`](../lib/nxui/include/nxui/core/ThreadPool.hpp) tiene tres trabajadores y tres entradas:

| | Para | Ejemplo |
| --- | --- | --- |
| `submit(tarea, true)` | Alguien lo está esperando | La carátula del juego elegido al cambiar de vista |
| `submit(tarea)` | Se verá pronto | Las carátulas de la página siguiente |
| `submitQuiet(tarea)` | Nadie lo espera | Revisar los temas, comprimir |

Las tranquilas van **de una en una y detrás del resto**. Sin eso, tres tareas largas ocupaban a los tres trabajadores (una duraba 2,7 s), y una
carátula que tarda 20 ms llegaba después de 700. Parecía una carátula lenta; era una cola.

Las tareas largas preguntan cada tanto si deben parar. Un juego no empieza hasta que el menú se ha cerrado, así que una tarea que no para es
tiempo que espera quien juega.

En la Switch, un hilo nuevo empieza en el **núcleo 0**, el que dibuja, con menos prioridad: solo trabaja en los huecos. Pásalo al 1 o al 2
(`moveToWorkerCores`).

## 5. No esperes: enseña lo que hay

- Cambiar de vista espera su carátula **0,12 s** como mucho. Después sigue con la imagen que tenía, y la nueva entra por el camino.
- Una imagen no se quita hasta que la siguiente está lista. Un hueco vacío se nota más que una imagen vieja.
- Al volver de un juego, la última imagen de HOME tapa la carga. Se retira cuando la pantalla está completa, con un límite de 0,6 s.

## 6. Moverse rápido por una lista

La primera versión esperaba 0,25 s tras cada movimiento para cargar el fondo, y cada movimiento empezaba la espera otra vez. A velocidad media
no llegaba **nunca**. Ahora:

- Carga al momento. Solo espera si mantienes la dirección apretada.
- Se leen por adelantado los tres vecinos de cada lado.
- Si el juego al que llegas ya estaba en camino, se **adopta**: no se cancela para pedirlo otra vez.
- Mientras te mueves, el paso de uno a otro es más corto.

## 7. Subir a la GPU

- Unas pocas imágenes por fotograma, no todas de golpe, y primero las que más se ven.
- El texto también usa esa memoria. Siempre se deja algo libre, o las letras desaparecen.
- No destruyas una textura que el último fotograma pueda estar usando. Espera a la GPU, o reutilízala.

## Cómo medir

Sin medir nos habríamos equivocado varias veces. La vista que «cargaba lento» estaba esperando en una cola.

1. Crea un archivo vacío `sdmc:/config/SwitchU/frame_log`. Desde el siguiente arranque, `menu.log` apunta cada fotograma lento y **qué** lo causó.
2. Usa el menú como siempre y lee `config/SwitchU/menu.log`. Cada línea lleva su hora.
3. Busca `slow` (fotogramas), `splash waited` (la vuelta), `layout-prefetch` (cambiar de vista), `[covers]` e `[icons]`.
4. Borra `frame_log` al terminar.

Lo que es lógica pura tiene una prueba que corre en el ordenador, y lo que depende del tiempo se puede **simular** ahí: una tarjeta SD falsa con
sus retrasos y el mismo código. Así funciona además ThreadSanitizer, que en la consola no. [Cómo ejecutarlas](DESARROLLO.md#pruebas).

## Lo que no funcionó

| Probamos | Por qué no |
| --- | --- |
| Cargar a la vez los tres archivos de miniaturas | Ocupaban a todos los trabajadores, y el fondo del juego llegaba después que HOME. |
| Soltar las carátulas de la página que dejas | Cada cambio de página las leía otra vez de la tarjeta. Solo se van si falta memoria, las más lejanas primero. |
| Las carátulas de todas las formas de una vez | Tras cambiar de forma, leía 1–2 s de la antigua. |
| `std::thread` con `detach()` | En libnx lanza una excepción y el menú se cierra. Usa `threadCreate`, o `join`. |
