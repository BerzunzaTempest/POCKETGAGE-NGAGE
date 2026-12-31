# PocketGage: Neo Geo Pocket para Nokia N-Gage

Emulador de **Neo Geo Pocket** y **Neo Geo Pocket Color** para el Nokia N-Gage / N-Gage QD (S60v1),
basado en el núcleo **RACE!** de libretro.

*English summary below.*

![Icono](docs/icon.png)

![Pantalla de inicio](docs/inicio.png)

Versión actual: **1.56**. Novedades en [CAMBIOS.md](CAMBIOS.md).

## Características

- Emula la consola a **60 cuadros por segundo** y muestra los que alcanza el teléfono (salto de
  cuadros automático, sin perder efectos que parpadean).
- Núcleo del procesador TLCS-900H optimizado para el ARM920T del N-Gage.
- **Pantalla completa** de 176x208, o el tamaño original de la consola.
- Sonido mono a 8 kHz (Z80 con DrZ80 en ensamblador ARM), con las voces digitalizadas de los juegos.
- **Partidas guardadas**: 5 ranuras por juego.
- El progreso del cartucho (archivo `.ngf`) se guarda solo cuando el juego lo escribe, y también al
  minimizar o salir.
- **Menú en 6 idiomas**: Español, English, Português, Italiano, Français e Indonesia.
- **Skins** para tapar las bandas negras alrededor de la imagen (vienen 9, más una plantilla).
- Botones configurables, volumen, brillo, contador de FPS, idioma del juego (inglés o japonés).
- Instalador **.sis** con icono en el menú del teléfono.

## Instalación

Necesitas una tarjeta de memoria (MMC) en el N-Gage. El emulador siempre se instala en ella (unidad `E:`).

1. Descarga `PocketGage_NGage_v1.56.sis` de [Releases](../../releases).
2. Pásalo al teléfono por **Bluetooth** (llega a **Mensajes**) o cópialo a la tarjeta y ábrelo con
   un explorador de archivos (X-plore, FExplorer).
3. Acepta la instalación. Crea la carpeta `E:\NGPC` con las skins en `E:\NGPC\SKINS`.
4. Copia tus juegos a **`E:\NGPC`**. Sirven los archivos `.ngc`, `.ngp` y `.npc`. Los `.zip`, `.7z` o
   `.rar` no funcionan: descomprímelos antes.
5. Abre **PocketGage** desde el menú de aplicaciones.

Los juegos **no se incluyen**: usa copias de tus propios cartuchos.

## Controles

| Tecla | Acción |
|---|---|
| Cruceta | Cruceta de la consola |
| 4 (o la tecla verde) | A |
| 5 (o el centro de la cruceta) | B |
| 0 (o #) | Option (según el juego, pausa u opciones) |
| Teclas laterales | Abrir y cerrar el menú |
| Edit (lápiz) + arriba/abajo | Volumen |
| Edit (lápiz) + izquierda/derecha | Menos o más brillo |

Los botones A, B y Option se pueden cambiar en Menú > Controles.

## Tamaño de la imagen

Se elige en Menú > Pantalla > Tamaño.

| Tamaño | Cómo se ve |
|---|---|
| 176x208 (el normal) | Llena toda la pantalla; la imagen queda un poco más alta |
| 176x167 | Usa todo el ancho y conserva la forma |
| 160x152 | El de la consola, con la skin alrededor |

## Skins

Imágenes BMP de **176x208** (24, 16, 8 o 4 bits) en `E:\NGPC\SKINS`. El juego ocupa el centro:
160x152 desde x=8, y=28. Se eligen en Menú > Pantalla > Skin y se ven completas con el tamaño
160x152; a pantalla completa no se ven. `PLANTILLA.bmp` sirve de base para
hacer las tuyas.

![Skins](docs/skins.png)

## Compilar

Hace falta el [ngage-toolchain](https://github.com/ngagesdk/ngage-toolchain) y el código fuente de su
SDL3 ya compilado para N-Gage: el controlador de sonido (`src/np_ngageaudio.cpp`) es una copia corregida
del de SDL3 y usa sus archivos internos.

```
cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=<ngage-toolchain>/cmake/ngage-toolchain.cmake -DSDL3_DIR=<ngage-toolchain>/sdk/extras/lib/cmake/SDL3 -DSDL_TREE=<fuente de SDL3> -DSDL_BUILD=<carpeta donde se compiló SDL3> -DCMAKE_BUILD_TYPE=Release
cmake --build build
powershell -ExecutionPolicy Bypass -File tools\pila64k.ps1 build\PocketGage.exe
```

El último paso pone 64 KB de pila en el ejecutable: con los 8 KB normales puede cerrarse.

Para el instalador, copia `PocketGage.exe` a la carpeta `sis` y ejecuta ahí
`makesis PocketGage.pkg PocketGage_NGage_v1.56.sis` (makesis del SDK 6.1).

Notas técnicas:
- `-fno-reorder-functions` es obligatorio con GCC 4.6: sin él, algunas funciones acaban en
  `.text.unlikely`, que no llega al `.exe`, y el programa se cierra con KERN-EXEC 3.
- `PocketGage.app` es un lanzador (UID 0xE124C600) que abre `E:\System\Apps\PocketGage\PocketGage.exe`
  (UID 0xE124C601) y da el icono del menú (`PocketGage.aif`, `PocketGage.mbm`).
- `src/tlcs900h.c` se compila además con `-fno-section-anchors -fno-toplevel-reorder`: usa registros
  globales y sus funciones más usadas van juntas, en orden, para aprovechar la memoria rápida del
  procesador.
- `src/np_tile_asm.c` lo escribe `tools/mktile.py`.
- Definiendo `NP_DIAG=1` (en `src/np_main.c`) se compila la versión de pruebas, con medidas de velocidad en `E:\NGPC\POCKETGAGE.LOG`.

## Créditos

- Port para N-Gage: **Berzunza_Tempest**
- RACE!: Judge_ (MHE), Flavor (port de GP2X), Thor (sonido, optimizaciones, port de GP32),
  Reesy (DrZ80), NeoPop_uk (NeoPop), Akop Karapetyan (port de PSP), theelf (versión de PSP),
  el equipo de libretro (núcleo RACE)
- N-Gage SDK, ngage-toolchain y SDL3 para N-Gage: Michael Fitzmayer (mupfdev),
  Anonymous Maarten (madebr) y la comunidad de Discord de N-Gage
- SDL3 (Sam Lantinga y colaboradores, licencia zlib): `src/np_ngageaudio.cpp` es una versión modificada
  de su controlador de sonido para N-Gage
- Mednafen (GPL 2): valores de memoria del arranque de la consola
- Fuentes DejaVu

Neo Geo Pocket es una marca de SNK. Proyecto no oficial, sin relación con SNK ni con Nokia.

## Licencia

GNU General Public License, versión 2 (ver `LICENSE`). DrZ80 también es GPL 2 (`src/DrZ80_gpl.txt`).

## English

**PocketGage** is a Neo Geo Pocket / Neo Geo Pocket Color emulator for the Nokia N-Gage / N-Gage QD,
based on the libretro **RACE!** core. It emulates at 60 fps with automatic frame skipping, has a
full-screen 176x208 picture (176x167 and the console's 160x152 are in Menu > Display > Size), an
optimized TLCS-900H core, 5 save-state slots per game, automatic cartridge saves, a menu in six
languages, skins for the screen borders
(seen with size 160x152), remappable buttons and a .sis installer with an icon.

**Installation:** install `PocketGage_NGage_v1.56.sis` (from Releases) on the memory card, copy your
own `.ngc` / `.ngp` / `.npc` files to `E:\NGPC` and start **PocketGage** from the applications menu.
Default buttons: 4 = A, 5 = B, 0 = Option. Side keys open the menu; Edit (pencil) + Up/Down changes the
volume, + Left/Right the brightness. See [CAMBIOS.md](CAMBIOS.md) for what is new in 1.56.

Games are not included. Licensed under the GPL 2.
