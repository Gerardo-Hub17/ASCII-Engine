#pragma once

#include <memory>
#include <string>
#include <vector>

#include "Input.hpp"
#include "../assets/FileSystem.hpp"
#include "../renderer/CellBuffer.hpp"
#include "../renderer/Framebuffer.hpp"
#include "../renderer/GlyphRenderer.hpp"
#include "../audio/Audio.hpp"

namespace ASCIIEngine {

class Level;
class Game;

struct EngineConfig {
    int cols = 80;
    int rows = 40;
    int samples = 1;            // 1 = rapido, 2 = mas fino (4 veces mas pixeles)
    float aspect = 4.0f / 3.0f; // ancho / alto de la pantalla
    std::string map = "maps/arena.aemap";
    ControlLabels labels;               // nombres de los controles para el tutorial
    bool tutorial = true;
    int sampleRate = 0;                 // 0 = sin sonido; si no, frecuencia del dispositivo
};

class Engine {
public:
    Engine();
    ~Engine();

    bool init(const FileSystem& fs, const EngineConfig& config, std::string& error);
    void resize(int cols, int rows, float aspect);
    void update(const InputState& input, float dt);
    const CellBuffer& render();

    CellBuffer& cells() { return cells_; }
    const FontLibrary& fonts() const { return fonts_; }
    Game& game() { return *game_; }
    const Game& game() const { return *game_; }
    void setLabels(const ControlLabels& labels);
    GlyphRenderer glyphs;
    Audio audio;                        // el backend llama a audio.render() para llenar el dispositivo

private:
    EngineConfig config_;
    FontLibrary fonts_;
    std::unique_ptr<Level> level_;
    std::unique_ptr<Game> game_;
    std::unique_ptr<Framebuffer> frame_;
    CellBuffer cells_;
    std::vector<SoundEvent> soundEvents_;
};

}
