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

- `assets/maps/*.aemap`: nivel (cajas, luces, cielo, niebla, armas, enemigos, modelos).
- `assets/models/*.obj` + `.mtl`: modelos exportados de Blender (Wavefront). Los colores de vertice se respetan.
  Cada objeto (`o`) del OBJ es una parte que se puede animar.
- `assets/models/*.aeanim`: animaciones (arma: reposo, caminar, disparo, recarga, cambio; enemigos: reposo, caminar, ataque).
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
| Disparar | B | ZR / R | FUEGO | F / Enter |
| Saltar | A | B / A | SALTO | Espacio |
| Dash | Z | ZL / B | DASH | E |
| Golpe al suelo (aire) / deslizar | C | Y / L | BAJA | C |
| Cambiar arma | + | X / Y | ARMA | Q |
| Recargar | - | A / X | RECARGA | R |
| Omitir tutorial | + y - a la vez | + y - a la vez / Z | OMITIR | P |
| Salir | HOME | HOME / START | atras | X |

El primer mapa es el **tutorial**: te enseña cada control mientras lo usas (el control
se resalta y la barra avanza al hacerlo), luego las armas y los enemigos. Al terminar
empiezan las oleadas. En terminal, `--tutorial 0` lo salta.

Animacion y efectos: balanceo y paso al caminar, inclinacion al esquivar, FOV al correr,
retroceso y fogonazo al disparar, recarga animada, cambio de arma con bajada/subida,
luces dinamicas (disparos, impactos, dash, llamas) y enemigos que se preparan, atacan y caminan.

Pistas del juego: el dash te hace invulnerable un instante, la sangre cura si estas cerca,
y las oleadas crecen. Salto en pared: pegate a una pared y salta (hasta 3 veces en el aire).
