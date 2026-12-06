# ASCII Engine Architecture

Version: 0.2

## 1. Core

The engine is written in C++17.

Core systems must remain independent
from platform-specific graphics APIs.

## 2. Graphics Pipeline

The initial rendering pipeline:

1. Load scene geometry.
2. Transform vertices into camera space.
3. Rasterize geometry through a graphics backend.
4. Produce a low-resolution color framebuffer.
5. Convert image regions into ASCII glyphs.
6. Apply RGB character colors.
7. Present the final image.

The renderer must preserve depth information.

## 3. Graphics Backends

Nintendo Wii:
- devkitPPC
- libogc
- GX

Android:
- Android NDK
- OpenGL ES

Desktop:
- Future development target.

## 4. ASCII Renderer

Responsibilities:

- Brightness analysis
- Glyph selection
- RGB color mapping
- Character atlas management
- Output resolution management

The initial converter will run on CPU.

GPU acceleration may be introduced later.

## 5. Math

Coordinate system:
- Right-handed
- Y-up
- Camera forward: -Z
- Column-major matrices
- Radians

## 6. Asset Pipeline

Source assets are imported and converted
into platform-compatible runtime resources.

The original files must remain untouched.

## 7. Platform Abstraction

Platform-specific code must be isolated
from the engine core.

No platform API should be required
by scene or math modules.

## 8. Estructura (v0.2)

    engine/assets    FileSystem (carpeta, empaquetado, capas), cargadores OBJ/MTL/.aemap
    engine/renderer  Rasterizer -> Framebuffer -> GlyphRenderer -> CellBuffer
    engine/core      Engine (une todo), Input
    game/            Logica del shooter (no conoce plataformas)
    platform/        terminal, wii (GX), android (GLES2): solo dibujan CellBuffer y leen controles
    tools/           make_font.py, embed.sh
