# ASCII Engine - Asset Formats

Version: 0.3
Status: Initial specification

## 0. Formatos implementados (v0.4)

### Modelos: Wavefront OBJ + MTL
Se exporta de Blender con Archivo > Exportar > Wavefront (.obj), con
"Triangular caras" y "Escribir materiales" activados.
Se leen `v` (con colores `v x y z r g b`), `f` (cualquier poligono, se
triangula), `usemtl` y `mtllib`. Las normales y UV se ignoran.
Los modelos miran hacia -Z, con los pies en y = 0.

**Partes animables:** cada objeto `o nombre` (o grupo `g nombre`) del OBJ es una
parte que un `.aeanim` puede mover por separado (brazos, cabeza, piernas, cilindro
del revolver...). Los triangulos sin `o` van a la parte `root`.

Claves del `.mtl`:

    Kd r g b            color base
    Ke r g b            brillo propio (no le afecta la luz)
    ae_font nombre      tipografia de assets/fonts
    ae_outline 1        contorno con - | / \
    ae_pattern tipo esc grid | brick | noise | stripes, tamano de la trama
    ae_double 1         dibuja ambas caras

### Niveles: .aemap
Una orden por linea; `#` inicia un comentario. Unidades en metros, Y arriba.

    mtllib <ruta.mtl>
    spawn x y z giro_grados
    ambient r g b
    sun dx dy dz  r g b
    sky r_cenit g b  r_horizonte g b  [fuente]
    fog r g b inicio fin
    light x y z  r g b  radio
    box x0 y0 z0 x1 y1 z1 material [nosolid]
    model <obj> x y z giro escala [solid]
    jumppad x y z fuerza
    flame x y z  r g b  radio velocidad     luz de llama que parpadea
    weapon nombre <obj> <aeanim> dano perdigones dispersion cadencia cargador recarga
    enemytype nombre <obj> <aeanim> vida velocidad dano puntos [opciones]
        range=m sight=m hit=0..1        alcance del golpe, vision, momento del golpe
        radius=m height=m               cuerpo (colision y navegacion), por tipo
        style=melee|charge              melee (defecto): perseguir y golpear;
                                        charge: embestida (ver abajo)
        trigger=m                       (charge) distancia a la que empieza a prepararse
        charge=m/s chargetime=s         (charge) velocidad de embestida y duracion de la subida
    enemy tipo x y z                        enemigos de las oleadas
    tutorial <archivo.aetut>                tutorial que se juega al empezar

`style=charge` exige en el `.aeanim` los clips `windup` (once), `charge` (loop) y `recover` (once).
Secuencia: perseguir, preparacion (pausa agachado; la direccion se fija 0.25 s antes de acabar),
embestida en linea recta (la punta de las puas golpea 0.8 m por delante), frenada.
Si choca con una pared la frenada dura mas. Un dash durante la embestida es esquiva perfecta.

La navegacion se genera sola desde las cajas: bloquea lo que sea mas alto que 1.15 m y este
dentro de la altura del enemigo, inflado por su `radius`. No requiere ningun archivo.

`recarga` son segundos. `hit` es el momento (0..1) de la animacion `attack` en que
cae el golpe del enemigo; antes de eso el enemigo parpadea en rojo como aviso.

La luz estatica se calcula al cargar (por vertice); las luces dinamicas (disparos,
explosiones, llamas, impactos) se suman cada cuadro solo a lo que tienen cerca.
Las rutas son relativas a `assets/`.

### Animaciones: .aeanim
Piezas rigidas con pivote, sin huesos de piel. Se genera con `tools/make_models.py`
o se escribe a mano.

    AEANIM 1
    muzzle x y z                  (armas) punta del canon, para el fogonazo
    part nombre px py pz [parent otra]   pivote de la parte (el padre se declara antes)
    clip nombre loop|once duracion
      key tiempo parte  rx ry rz  [tx ty tz]    (rotacion en grados, traslacion en metros;
                                                 interpolacion suave entre keys)

Clips que usa el juego. Arma: `idle walk fire reload swap_in swap_out`.
Enemigo: `idle walk attack` (melee) o `idle walk windup charge recover` (charge). Si falta uno, se usa la pose de reposo.

### Tutorial: .aetut

    AETUT 1
    step id
    title TITULO
    text una linea de texto (usa {move} {look} {fire} {jump} {dash} {slide} {swap} {reload} {skip})
    highlight move|look|fire|jump|dash|slide|swap|reload
    enemy tipo                    muestra la ficha (vida, velocidad, dano)
    weapon nombre                 fuerza esa arma al empezar el paso
    spawn tipo x y z              aparece un enemigo (alerta)
    heal / refill                 vida / municion al empezar
    goal wait|move|look|jump|dash|slide|slam|walljump|pad|fire|reload|swap|kill  cantidad
    goal kill all                 matar a todos los que aparecen en el paso

Los `{...}` se sustituyen por el nombre del control de cada plataforma.

## 1. 3D Models

Source format:
- glTF 2.0
- GLB preferred

Creation software:
- Blender

Supported asset goals:
- Static meshes
- Vertex positions
- Normals
- UV coordinates
- Vertex colors
- Materials
- Skeletal animation
- Animation clips

The engine will use an asset compiler to convert
source models into optimized runtime resources.

Proposed runtime format:
- AEMESH

## 2. Textures

Source format:
- PNG
- RGB and RGBA

Proposed runtime format:
- AETEX

Texture color data is interpreted as sRGB.
Lighting calculations will use linear color values.

## 3. Audio

Sound effects:
- WAV PCM

Music:
- OGG Vorbis

Audio processing and platform-specific
decoding will be handled by the audio subsystem.

## 4. Fonts

Implementado: `.aefont` (texto). Se genera desde cualquier TTF/OTF con
`tools/make_font.py` o se dibuja por codigo.

    AEFONT 1 8 12
    # comentario
    g <codepoint en hex> <96 digitos hex>

Cada glifo mide 8x12 pixeles; cada digito hex (0-f) es la opacidad de un
pixel, fila por fila. El primer glifo debe ser el vacio (espacio).
`terminal` se carga primero y aporta el texto y los caracteres de borde.
El motor elige el glifo comparando 6 regiones (2x3) de la celda.

The engine must support configurable glyph
spacing, character dimensions and density ramps.

## 5. Runtime Resources

Proposed extensions:

- .aemesh: geometry and mesh data
- .aetex: optimized texture data
- .aeaudio: compiled audio data

These formats will be versioned and documented
before their implementation.

## 6. Compatibility

Original assets must never be modified
by the asset compiler.

Compiled resources must support:
- Nintendo Wii
- Android
- Future desktop platforms

The binary format must define its byte order
explicitly and must not rely on native
structure alignment.
