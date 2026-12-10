#include "Engine.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "Game.hpp"
#include "../assets/Level.hpp"

namespace ASCIIEngine {

Engine::Engine() = default;
Engine::~Engine() = default;

bool Engine::init(const FileSystem& fs, const EngineConfig& config, std::string& error) {
    config_ = config;
    fs_ = &fs;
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
    detail_ = std::max(0, std::min(config.detail, DETAIL_LEVELS - 1));
    mode_ = config.mode;
    game_.reset(new Game());
    game_->start(level_.get(), config.labels, config.tutorial);
    resize(config.cols, config.rows, config.aspect);
    return true;
}

bool Engine::changeLevel(const std::string& mapPath, bool withTutorial) {
    if (!fs_ || !game_)
        return false;

    std::unique_ptr<Level> next(new Level());
    std::string error;

    if (!next->load(*fs_, fonts_, mapPath, error)) {
        game_->clearLevelRequest();
        showMessage("No se pudo cargar " + mapPath);
        return false;
    }

    // El juego nuevo empieza antes de soltar el nivel viejo.
    const Carry carry = game_->carry();
    game_->start(next.get(), config_.labels, withTutorial, &carry);
    level_ = std::move(next);
    config_.map = mapPath;
    return true;
}

void Engine::setLabels(const ControlLabels& labels) {
    config_.labels = labels;

    if (game_)
        game_->setLabels(labels);
}

namespace {

const float DETAIL_SCALE[Engine::DETAIL_LEVELS] = {0.6f, 0.8f, 1.0f, 1.3f, 1.7f, 2.2f};

int roundUp4(float v) {
    return std::max(32, (static_cast<int>(std::ceil(v)) + 3) & ~3);
}

}

Engine::Layout Engine::layoutFor(int level, RenderMode mode) const {
    level = std::max(0, std::min(level, DETAIL_LEVELS - 1));
    const float s = DETAIL_SCALE[level];
    Layout L;

    if (mode == RenderMode::Graphics) {
        // El HUD queda en la cuadricula base; el detalle sube los pixeles de la imagen.
        L.cols = baseCols_;
        L.rows = baseRows_;
        float w = baseCols_ * config_.graphicsScale * s;
        float h = baseRows_ * config_.graphicsScale * 1.5f * s;

        if (w * h > config_.maxPixels) {
            const float f = std::sqrt(config_.maxPixels / (w * h));
            w *= f;
            h *= f;
            L.clamped = true;
        }

        L.width = roundUp4(w);
        L.height = roundUp4(h);
        return L;
    }

    float cols = baseCols_, rows = baseRows_;

    if (config_.scalableGrid) {
        cols *= s;
        rows *= s;
    }

    int c = std::max(20, std::min(static_cast<int>(cols + 0.5f), 240));
    int r = std::max(10, std::min(static_cast<int>(rows + 0.5f), 135));

    if (c * r > config_.maxCells) {
        const float f = std::sqrt(static_cast<float>(config_.maxCells) / (c * r));
        c = std::max(20, static_cast<int>(c * f));
        r = std::max(10, static_cast<int>(r * f));
        L.clamped = true;
    }

    // Cada celda se muestrea con k x k subpuntos por region; si no cabe, se baja k.
    int k = config_.scalableGrid ? config_.samples : 1 + level / 2;
    k = std::max(1, std::min(k, 3));

    while (k > 1 && static_cast<long long>(c) * 2 * k * r * 3 * k > config_.maxPixels)
        --k;

    if (static_cast<long long>(c) * r * 6 > config_.maxPixels) {
        const float f = std::sqrt(config_.maxPixels / (c * r * 6.0f));
        c = std::max(20, static_cast<int>(c * f));
        r = std::max(10, static_cast<int>(r * f));
        L.clamped = true;
    }

    L.cols = c;
    L.rows = r;
    L.samples = k;
    L.width = c * 2 * k;
    L.height = r * 3 * k;
    return L;
}

int Engine::detailCount() const {
    int count = 1;

    for (int i = 0; i < DETAIL_LEVELS && !layoutFor(i, mode_).clamped; ++i)
        count = i + 1;

    return count;
}

float Engine::detailScale() const {
    return DETAIL_SCALE[std::max(0, std::min(detail_, DETAIL_LEVELS - 1))];
}

void Engine::rebuild() {
    detail_ = std::max(0, std::min(detail_, detailCount() - 1));
    const Layout L = layoutFor(detail_, mode_);

    cells_.resize(L.cols, L.rows);
    cells_.overlay = mode_ == RenderMode::Graphics;
    frame_.reset(new Framebuffer(L.width, L.height));

    if (cells_.overlay)
        cells_.clearOverlay();
}

void Engine::showMessage(const std::string& text) {
    message_ = text;
    messageTime_ = 1.8f;
}

void Engine::setDetail(int level, bool announce) {
    level = std::max(0, std::min(level, detailCount() - 1));

    if (level == detail_ && frame_)
        return;

    detail_ = level;
    rebuild();
    settingsDirty_ = true;

    if (announce) {
        char text[64];
        std::snprintf(text, sizeof(text), "DETALLE %d/%d  (x%.1f)", detail_ + 1, detailCount(),
                      detailScale());
        showMessage(text);
    }
}

void Engine::setMode(RenderMode mode, bool announce) {
    if (mode == mode_ && frame_)
        return;

    mode_ = mode;
    rebuild();
    settingsDirty_ = true;

    if (announce)
        showMessage(mode_ == RenderMode::Graphics ? "MODO: GRAFICOS" : "MODO: CARACTERES");
}

bool Engine::settingsChanged() {
    const bool dirty = settingsDirty_;
    settingsDirty_ = false;
    return dirty;
}

void Engine::resize(int cols, int rows, float aspect) {
    baseCols_ = std::max(20, std::min(cols, 240));
    baseRows_ = std::max(10, std::min(rows, 135));
    config_.cols = baseCols_;
    config_.rows = baseRows_;
    config_.aspect = aspect > 0.1f ? aspect : 4.0f / 3.0f;
    rebuild();
}

std::vector<uint8_t> Engine::toRGB(int& width, int& height) const {
    return cells_.toRGB(fonts_, width, height, graphics() ? frame_.get() : nullptr);
}

void Engine::update(const InputState& input, float dt) {
    if (!game_)
        return;

    messageTime_ = std::max(0.0f, messageTime_ - dt);
    game_->update(input, dt);

    // Fin de tutorial o de nivel: carga el siguiente.
    if (!game_->levelRequest().empty()) {
        const std::string next = game_->levelRequest();
        changeLevel(next);
    }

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

    if (graphics())
        cells_.clearOverlay();   // la imagen ya esta; las celdas solo llevan el HUD
    else
        glyphs.convert(*frame_, fonts_, cells_);

    game_->renderHud(cells_, fonts_);

    // Aviso breve al cambiar el detalle o el modo.
    if (messageTime_ > 0 && cells_.cols > 30 && cells_.rows > 12) {
        const int length = static_cast<int>(message_.size());
        const int x = (cells_.cols - length) / 2, y = cells_.rows - 4;
        cells_.fillRect(x - 1, y, length + 2, 1, {12, 12, 16});
        cells_.print(fonts_, 0, x, y, message_, {255, 230, 120});
    }

    return cells_;
}

}
