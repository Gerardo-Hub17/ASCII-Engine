#include "Engine.hpp"

#include <algorithm>

#include "Game.hpp"
#include "../assets/Level.hpp"

namespace ASCIIEngine {

Engine::Engine() = default;
Engine::~Engine() = default;

bool Engine::init(const FileSystem& fs, const EngineConfig& config, std::string& error) {
    config_ = config;
    fonts_ = FontLibrary{};

    // "terminal" va primero: da el glifo vacio, los bordes y el texto.
    if (!fonts_.load(fs, "terminal", error))
        return false;

    level_.reset(new Level());

    if (!level_->load(fs, fonts_, config.map, error))
        return false;

    // Fuente usada por el HUD (opcional).
    std::string ignored;
    if (fonts_.find("gothic") < 0)
        fonts_.load(fs, "gothic", ignored);

    audio.init(config.sampleRate);
    game_.reset(new Game());
    game_->start(level_.get(), config.labels, config.tutorial);
    resize(config.cols, config.rows, config.aspect);
    return true;
}

void Engine::setLabels(const ControlLabels& labels) {
    config_.labels = labels;

    if (game_)
        game_->setLabels(labels);
}

void Engine::resize(int cols, int rows, float aspect) {
    config_.cols = std::max(20, std::min(cols, 240));
    config_.rows = std::max(10, std::min(rows, 135));
    config_.aspect = aspect > 0.1f ? aspect : 4.0f / 3.0f;

    int k = std::max(1, std::min(config_.samples, 3));
    cells_.resize(config_.cols, config_.rows);
    frame_.reset(new Framebuffer(config_.cols * 2 * k, config_.rows * 3 * k));
}

void Engine::update(const InputState& input, float dt) {
    if (!game_)
        return;

    game_->update(input, dt);

    // Los sonidos del juego se reparten en estereo segun donde esta el jugador.
    soundEvents_.clear();
    game_->takeSounds(soundEvents_);

    if (!audio.ready())
        return;

    const Vector3 ear = game_->position() + Vector3(0, game_->eyeHeightNow(), 0);
    const float yaw = game_->yaw();
    const Vector3 right(std::cos(yaw), 0, -std::sin(yaw));

    for (const SoundEvent& e : soundEvents_) {
        float volume = e.volume, pan = 0.0f;

        if (e.positional) {
            Vector3 d = e.position - ear;
            const float distance = d.length();

            // Se oye menos con la distancia y se desplaza hacia su lado.
            volume *= 1.0f / (1.0f + distance * distance / 90.0f);

            if (distance > 0.5f)
                pan = Vector3::dot(d * (1.0f / distance), right) * 0.85f;
        }

        if (volume > 0.01f)
            audio.play(e.id, volume, pan, e.pitch);
    }

    audio.setMusic(game_->musicIntensity(), game_->musicOn());
}

const CellBuffer& Engine::render() {
    game_->renderWorld(*frame_, config_.aspect);
    glyphs.convert(*frame_, fonts_, cells_);
    game_->renderHud(cells_, fonts_);
    return cells_;
}

}
