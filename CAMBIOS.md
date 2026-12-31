# Cambios

## 1.56

- **Pantalla completa de 176x208**, ahora por defecto. En Menú > Pantalla > Tamaño también están 176x167 (conserva
  la forma) y 160x152 (el de la consola, con la skin alrededor).
- **Mejor rendimiento en general**:
  - El procesador de la consola se imita con menos trabajo.
  - Se reconocen más tipos de espera de los juegos. Neo Geo Cup '98 y Pocket Tennis, que iban muy lentos, ahora
    van fluidos.
  - Las imágenes y las líneas que no cambian ya no se vuelven a dibujar ni a enviar a la pantalla.
  - Las pausas entre cuadros se ajustan mejor al reloj del teléfono y se pierden menos imágenes.
- Corregido: al reiniciar un juego los colores quedaban mal.

### English

- **Full-screen 176x208 picture**, now the default. Menu > Display > Size also has 176x167 (keeps the shape) and
  160x152 (the console's own, with the skin around it).
- **Better performance overall**: faster CPU core, more kinds of wait loops detected (Neo Geo Cup '98 and Pocket
  Tennis were very slow and now run smoothly), pictures and lines that do not change are neither drawn nor sent
  again, and better frame pacing.
- Fixed: wrong colours after resetting a game.

## 1.55

- La pantalla de inicio sale siempre al abrir el emulador, durante 2.5 segundos (una tecla la salta).
- Al elegir o cambiar de juego sale siempre la misma pantalla: solo "Cargando...", con la franja de colores.

### English

- The start screen is always shown when the emulator opens, for 2.5 seconds (a key skips it).
- Choosing or changing a game always shows the same screen: only "Loading...", with the colour band.

## 1.54

- Dibujo nuevo, por bloques y con bucles en ensamblador ARM: más rápido.
- Imagen **Por líneas** por defecto: dibuja como la consola y los efectos se ven bien. **Completa** sigue en el menú.
- Las esperas de los juegos se detectan mejor y dejan más tiempo libre al teléfono.
- Las voces digitalizadas suenan a su velocidad y ya no reinician la música.
- Sonido corregido al volver de otra aplicación.
- Volumen más parejo: los niveles bajos ahora sí suenan bajo.
- La partida del cartucho se escribe una sola vez cuando el juego termina de guardar. Antes algunos juegos la
  escribían cientos de veces y se detenían.
- El registro espera en memoria mientras juegas, sin pausas por escribir en la tarjeta.
- Botones por defecto: **4 = A y 5 = B**, uno junto al otro como en la consola. Se cambian en Menú > Controles.
- Lápiz + derecha sube el brillo y lápiz + izquierda lo baja.
- Pantalla de inicio con fondo y skin PUNTOS la primera vez.

### English

- New tile renderer with ARM assembly loops: faster.
- Picture **By lines** is now the default, exact like the console; **Whole** is still in the menu.
- Better detection of the games' wait loops.
- Digitized voices play at their own speed and no longer restart the music.
- Sound fixed when returning from another application.
- More even volume steps; cartridge saves are written once, not hundreds of times.
- Default buttons: **4 = A, 5 = B**. Pencil + Right is brighter.
- New start screen; the PUNTOS skin is used the first time.

## 1.53

- Primera versión pública.
