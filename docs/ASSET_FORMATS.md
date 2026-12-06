# ASCII Engine - Asset Formats

Version: 0.1
Status: Initial specification

## 0. Formatos implementados (v0.1)

### Modelos: Wavefront OBJ + MTL
Se exporta de Blender con Archivo > Exportar > Wavefront (.obj), con
"Triangular caras" y "Escribir materiales" activados.
Se leen `v` (con colores `v x y z r g b`), `f` (cualquier poligono, se
triangula), `usemtl` y `mtllib`. Las normales y UV se ignoran.
Los modelos miran hacia -Z, con los pies en y = 0.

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
    weapon nombre <obj> dano perdigones dispersion cadencia
    enemytype nombre <obj> vida velocidad dano puntos
    enemy tipo x y z

La luz se calcula al cargar (por vertice). Las rutas son relativas a `assets/`.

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
