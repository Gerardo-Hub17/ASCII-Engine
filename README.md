# ASCII Engine

Motor de juego en C++17 donde **todo lo que se ve son caracteres a color**.
Objetivo: un shooter rapido tipo Ultrakill para Wii y Android.

## Como se dibuja

1. Un rasterizador 3D por software dibuja a baja resolucion (2x3 pixeles por celda, o 4x con `samples = 2`):
   profundidad, recorte, niebla, luz por vertice y patrones.
2. `GlyphRenderer` mira cada celda y elige **el caracter cuya forma se parece mas**
   (no solo por brillo), de la **tipografia del material** (cada material puede usar una distinta).
3. El color sale del promedio de la celda: caracter de un color, fondo de otro.
4. Las siluetas se marcan con `- | / \`.
5. Cada plataforma solo dibuja una lista de celdas (`CellBuffer`).

## Tipografias (`assets/fonts/*.aefont`)

| Nombre    | Aspecto                              |
|-----------|--------------------------------------|
| terminal  | letras y numeros (DejaVu Sans Mono)  |
| gothic    | fraktur, para carne y titulos        |
| blocks    | bloques y cuadrantes                 |
| lines     | lineas, rejillas, tramas             |
| braille   | los 255 patrones braille (puntos)    |
| shapes    | circulos, rombos, puntos             |
| runes     | runas inventadas                     |

Crear una nueva desde cualquier TTF/OTF (necesita Pillow):

    python tools/make_font.py ttf MiFuente.ttf assets/fonts/mia.aefont

y usarla en un material con `ae_font mia`. No hay que tocar codigo.

## Archivos del juego

Nada de geometria va en el codigo.

- `assets/maps/*.aemap`: nivel (cajas, luces, cielo, niebla, armas, enemigos, modelos). `common.aemap`
  guarda las armas y enemigos compartidos; `arena.aemap` es el tutorial (y las oleadas con `--tutorial 0`)
  y `plaza.aemap` es el nivel 1 de la campaña: una plaza de toros soleada con combates por zonas,
  rejas que se cierran, puntos de control, balas limitadas y el jefe minotauro.
- `assets/models/*.obj` + `.mtl`: modelos exportados de Blender (Wavefront). Los colores de vertice se respetan.
  Cada objeto (`o`) del OBJ es una parte que se puede animar.
- `assets/models/*.aeanim`: animaciones (arma: reposo, caminar, disparo, recarga, cambio; enemigos: reposo, caminar, ataque; el Husk y los toros ademas: preparacion, embestida, frenada; el minotauro suma pisoton y rugido).
- `assets/tutorials/*.aetut`: guion del tutorial (pasos, textos, objetivos, enemigos).
- `assets/fonts/*.aefont`: tipografias.

Claves extra en el `.mtl`: `ae_font`, `ae_outline`, `ae_pattern` (`grid|brick|noise|stripes`), `ae_double`, `Ke`.
Formato completo en `docs/ASSET_FORMATS.md`.

En Wii y Android los archivos del juego van **dentro** del ejecutable, pero si pones una carpeta
`assets/` aparte, esa tiene prioridad (ideal para probar un mapa sin recompilar):

- Wii: `sd:/apps/asciiengine/assets/` o `usb:/apps/asciiengine/assets/`
- Android: `Android/data/com.gerardo.asciiengine/files/assets/`

## Compilar

    cmake -S . -B build && cmake --build build -j
    ./build/ascii_tests assets          # pruebas
    ./build/ascii_terminal              # juego en la terminal (Termux)

Wii (`.dol`) y Android (`.apk`) los compila GitHub Actions; descargalos en *Actions > Artifacts*.
Wii: copia la carpeta `apps/` del artefacto a la SD.

## Controles

| | Wii (Nunchuk + Wiimote) | Wii (Classic / GameCube) | Android | Terminal |
|---|---|---|---|---|
| Mover | Nunchuk | stick izq. | stick tactil izq. | WASD |
| Apuntar | puntero IR / cruceta | stick der. | arrastrar a la derecha | IJKL / flechas |
| Disparar / golpear (puños) | B | ZR / R | FUEGO | F / Enter |
| Saltar | A | B / A | SALTO | Espacio |
| Dash | Z | ZL / B | DASH | E |
| Golpe al suelo (aire) / deslizar (dura ~1 s, se recupera) | C | Y / L | BAJA | C |
| Cambiar arma | + | X / Y | ARMA | Q |
| Recargar / agarrar y lanzar (puños) | - | A / X | RECARGA | R |
| Omitir tutorial | + y - a la vez | + y - a la vez / Z | OMITIR | P |
| Detalle - / + | 1 (cicla, solo con Nunchuk) | cruceta izq. / der. | DET - / DET + (arriba a la derecha) | [ / ] |
| Caracteres <-> graficos | 2 (solo con Nunchuk) | cruceta arriba | LETRAS / GRAFICOS (arriba a la derecha) | G |
| Salir | HOME | HOME / START | atras | X |

El primer mapa es el **tutorial**: te enseña cada control mientras lo usas (el control
se resalta y la barra avanza al hacerlo), luego las armas, los puños y las **tres rondas**
de muñecos de trapo. Al terminar pasas al **nivel 1 de la campaña** (*La Plaza*), llevandote
el arma y las balas que tengas. En terminal, `--tutorial 0` salta el tutorial y deja la arena de
oleadas infinitas; `--map maps/plaza.aemap` abre la campaña directamente.

Campaña (nivel 1):

- Recorrido lineal: calle, plaza del mercado, callejon, patio de la iglesia, corrales y el **ruedo**.
- Cada zona de combate **cierra las rejas** a tu espalda y las abre al vencer todas las oleadas.
- **Toros**: el novillo es pequeño y veloz, el toro pesado. Embisten de lejos (esquiva con dash o
  lateral, como a un toro) y dan cornadas si los tienes encima.
- **Puntos de control** (campana): al morir vuelves al ultimo, con el combate reiniciado.
- **Jefe minotauro**: puñetazos, embestida y un **pisoton con onda de choque** (salta, usa dash o
  ponte tras un pilar). Al 50% de vida ruge, se enfurece e invoca novillos.
- Pisar la salida con todos los combates hechos muestra el resultado del nivel.

Municion y puños:

- Las armas **no tienen balas infinitas**: cada una lleva cargador y repuesto (con tope).
  Recargar gasta repuesto; sin repuesto no hay recarga.
- Algunos enemigos **sueltan paquetes de balas** al morir (mas probable cuanto menos te quede);
  acercate y se recogen solos. Si la reserva de esa arma esta llena, el paquete se queda en el suelo.
- Sin ninguna bala, disparar cambia solo a los **puños**: golpean (alterna mano) y con
  `Recargar` **agarran** al enemigo que tienes delante. Sujeto no puede atacar y los golpes hacen mas
  dano; `Recargar` otra vez lo **lanza** (daña al chocar con paredes y otros enemigos). Un enemigo
  aturdido (lanzado o estrellado) recibe el doble.
- El deslizamiento dura poco (barra DESL): se vacia y hay que soltar el boton para volver a usarlo.

Imagen (detalle y modo grafico):

- **Detalle** (6 niveles): mas celdas = caracteres mas pequenos y mas definicion. El nivel 3 de 6
  es la cuadricula base. En el modo grafico sube los pixeles de la imagen. Cada dispositivo tiene
  su tope (Wii: pocas celdas y pixeles; Android: hasta unos 400 mil pixeles por cuadro), asi que
  en la Wii hay menos niveles disponibles. Si el juego va lento, baja un nivel.
- **Modo grafico**: quita los caracteres y muestra el render normal en pixeles; el HUD y el
  tutorial siguen siendo texto encima. En la terminal cada celda son dos pixeles (medio bloque).
  En terminal el tamano de las celdas lo fija tu terminal, asi que alli el detalle solo afina el muestreo.
- Los dos ajustes se recuerdan: Android (almacenamiento interno `settings.cfg`), Wii
  (`sd:/apps/asciiengine/settings.cfg` o `usb:/...`), terminal (`~/.asciiengine.cfg`).
  Opciones de terminal: `--detail 0..5` y `--view characters|graphics`.
- En la Wii con solo Wiimote (sin Nunchuk ni Classic) los botones 1 y 2 son dash y deslizar, asi que
  los ajustes de imagen no estan disponibles; usa un mando GameCube, Classic o el Nunchuk.

Animacion y efectos: balanceo y paso al caminar, inclinacion al esquivar, FOV al correr,
retroceso y fogonazo al disparar, recarga animada, cambio de arma con bajada/subida,
luces dinamicas (disparos, impactos, dash, llamas) y enemigos que se preparan, atacan y caminan.

Enemigos:

- **Husk** (rojo): rapido y con pausas. Se agacha y rasca el suelo como un corredor en la
  linea de salida, fija su direccion y embiste en linea recta con las puas de los cuernos como
  lanza. Esquivarlo es como esquivar a un toro: aparta el cuerpo de lado (o usa el dash, que
  cuenta como esquiva perfecta y da estilo) justo cuando arranca. Si falla y se estrella contra
  una pared, queda aturdido un buen rato: es tu momento para dispararle.
- **Brute**: gorila acorazado: joroba, cabeza pequeña hundida entre los hombros, hombreras con púas
  y puños enormes. Lento, pero su golpe avisa con un parpadeo rojo.

Navegacion: al cargar el mapa se construye una malla del suelo a partir de las cajas
(`game/Navigation.*`). Un unico campo de distancias hacia el jugador se recalcula unas
4 veces por segundo y todos los enemigos lo siguen, rodeando obstaculos en vez de atorarse.
Si aun asi uno se queda sin avanzar, rodea de lado un momento.

Sonido: todo se sintetiza al iniciar (no hay archivos de audio): disparos, recarga, pasos,
golpes, enemigos y una musica que sube de intensidad con el combate.

- Android: AAudio. Wii: ASND (32 kHz). PC/terminal: se manda a `paplay`, `aplay`, `play` (sox)
  o `ffplay`. En Termux: `pkg install pulseaudio` y `pulseaudio --start` (o `pkg install sox`).
  `--sound 0` lo desactiva.

Pistas del juego: el dash te hace invulnerable un instante, la sangre cura si estas cerca,
y las oleadas crecen. Salto en pared: pegate a una pared y salta (hasta 3 veces en el aire).
