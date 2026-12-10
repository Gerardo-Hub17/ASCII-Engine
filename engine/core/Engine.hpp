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

// Como se muestra el mundo: con caracteres, o como imagen normal (el HUD sigue siendo texto).
enum class RenderMode { Characters = 0, Graphics = 1 };

struct EngineConfig {
    int cols = 80;
    int rows = 40;
    int samples = 1;            // 1 = rapido, 2 = mas fino (4 veces mas pixeles)
    float aspect = 4.0f / 3.0f; // ancho / alto de la pantalla
    std::string map = "maps/arena.aemap";
    ControlLabels labels;               // nombres de los controles para el tutorial
    bool tutorial = true;
    int sampleRate = 0;                 // 0 = sin sonido; si no, frecuencia del dispositivo

    // Nivel de detalle: 0..5, el 2 es el tamano de celda base (cols x rows).
    int detail = 2;
    RenderMode mode = RenderMode::Characters;
    bool scalableGrid = true;           // false: la cuadricula es fija (terminal) y el detalle solo afina el muestreo
    int maxCells = 32400;               // tope de celdas por cuadro (Wii: limite de GX)
    int maxPixels = 600000;             // tope de pixeles a rasterizar por cuadro
    float graphicsScale = 4.0f;         // modo graficos: pixeles por ancho de celda base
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

    // Carga otro nivel y se lleva las balas y el arma. Devuelve false (y sigue en el actual)
    // si el archivo falla.
    bool changeLevel(const std::string& mapPath, bool withTutorial = true);

    // --- Detalle y modo de dibujo ---
    static constexpr int DETAIL_LEVELS = 6;
    int detail() const { return detail_; }
    int detailCount() const;                       // niveles que caben en este dispositivo y modo
    float detailScale() const;                     // multiplicador de la cuadricula (1.0 = base)
    void setDetail(int level, bool announce = true);
    RenderMode mode() const { return mode_; }
    void setMode(RenderMode mode, bool announce = true);
    bool settingsChanged();                        // true una vez tras cada cambio (para guardar)

    // Modo graficos: imagen del mundo en pixeles; las celdas son solo el HUD encima.
    const Framebuffer& image() const { return *frame_; }
    // Cuadro completo a RGB (capturas y pruebas): caracteres, o imagen + HUD.
    std::vector<uint8_t> toRGB(int& width, int& height) const;
    bool graphics() const { return mode_ == RenderMode::Graphics; }

    GlyphRenderer glyphs;
    Audio audio;                        // el backend llama a audio.render() para llenar el dispositivo

private:
    struct Layout {
        int cols = 0, rows = 0, samples = 1, width = 0, height = 0;
        bool clamped = false;
    };

    Layout layoutFor(int level, RenderMode mode) const;
    void rebuild();
    void showMessage(const std::string& text);

    EngineConfig config_;
    const FileSystem* fs_ = nullptr;
    int baseCols_ = 80, baseRows_ = 40;
    int detail_ = 2;
    RenderMode mode_ = RenderMode::Characters;
    bool settingsDirty_ = false;
    std::string message_;
    float messageTime_ = 0;
    FontLibrary fonts_;
    std::unique_ptr<Level> level_;
    std::unique_ptr<Game> game_;
    std::unique_ptr<Framebuffer> frame_;
    CellBuffer cells_;
    std::vector<SoundEvent> soundEvents_;
};

}
