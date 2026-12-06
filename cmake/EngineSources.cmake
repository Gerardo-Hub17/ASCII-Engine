# Lista unica de fuentes del motor y del juego (PC y Android).
set(ASCII_ENGINE_SOURCES
    ${ASCII_ROOT}/engine/assets/Animation.cpp
    ${ASCII_ROOT}/engine/assets/FileSystem.cpp
    ${ASCII_ROOT}/engine/assets/MapLoader.cpp
    ${ASCII_ROOT}/engine/assets/ObjLoader.cpp
    ${ASCII_ROOT}/engine/assets/Tutorial.cpp
    ${ASCII_ROOT}/engine/core/Engine.cpp
    ${ASCII_ROOT}/engine/renderer/CellBuffer.cpp
    ${ASCII_ROOT}/engine/renderer/GlyphFont.cpp
    ${ASCII_ROOT}/engine/renderer/GlyphRenderer.cpp
    ${ASCII_ROOT}/engine/renderer/Rasterizer.cpp
    ${ASCII_ROOT}/game/Game.cpp
)
set(ASCII_ENGINE_INCLUDES
    ${ASCII_ROOT}/engine
    ${ASCII_ROOT}/game
)
