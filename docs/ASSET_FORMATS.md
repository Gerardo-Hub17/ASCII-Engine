# ASCII Engine - Asset Formats

Version: 0.1
Status: Initial specification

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

Source assets:
- Bitmap font atlas
- PNG glyph atlas
- Font descriptor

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
