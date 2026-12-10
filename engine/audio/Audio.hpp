#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

#include "../math/Vector3.hpp"

namespace ASCIIEngine {

// Todos los sonidos del juego. Se sintetizan por codigo al iniciar (no hay
// archivos de audio): asi pesan casi nada y funcionan igual en todas las plataformas.
enum class Sfx : uint8_t {
    Revolver, Shotgun, Empty,
    ReloadEject, ReloadLoad, ReloadClose, SwapOut, SwapIn,
    Step, Jump, Land, Dash, Slide, Slam, WallJump, Pad,
    HitMarker, Hit, Kill, PlayerHurt, Death,
    EnemyWindup, EnemyCharge, EnemyAttack, StepLight, StepHeavy, Crash, Dodge, Spawn,
    Wave, Ding,
    Punch, PunchHit, Grab, Throw, Pickup, Hop,
    Roar, Shockwave, Gate, Fanfare, Bell,
    Count
};

// Un sonido pedido por el juego. Engine lo convierte en estereo segun donde
// este el jugador, asi Game no sabe nada del dispositivo de audio.
struct SoundEvent {
    Sfx id = Sfx::Revolver;
    Vector3 position;
    float volume = 1.0f;
    float pitch = 1.0f;
    bool positional = false;
};

// Mezclador estereo con musica procedural.
//
// Hilos: el juego llama a play()/setMusic() desde un hilo; render() puede
// llamarse desde otro (Android) o desde el mismo (Wii, terminal). La
// comunicacion es una cola sin bloqueos de un productor y un consumidor.
class Audio {
public:
    Audio();

    // Sintetiza los sonidos. sampleRate 0 = sin audio. Devuelve false si falla.
    bool init(int sampleRate);
    bool ready() const { return rate_ > 0; }
    int sampleRate() const { return rate_; }

    // --- hilo del juego ---
    // pan -1 (izquierda) .. 1 (derecha); pitch 1 = normal.
    void play(Sfx id, float volume = 1.0f, float pan = 0.0f, float pitch = 1.0f);
    // intensidad 0..1: capas de la musica (0 = solo ambiente, 1 = todo).
    void setMusic(float intensity, bool on = true);
    void setVolumes(float sfx, float music);

    // --- hilo de audio ---
    // Escribe `frames` cuadros estereo (L R intercalados) de 16 bits.
    void render(int16_t* out, int frames);

    // Para pruebas.
    int sampleLength(Sfx id) const;
    const std::vector<int16_t>& sample(Sfx id) const { return bank_[static_cast<int>(id)]; }
    int activeVoices() const;

private:
    struct Command {
        uint8_t kind = 0;      // 1 = sonido, 2 = musica, 3 = volumenes
        Sfx id = Sfx::Revolver;
        float a = 0, b = 0, c = 0;
        bool on = false;
    };

    struct Voice {
        const int16_t* data = nullptr;
        int length = 0;
        float position = 0, step = 1, left = 0, right = 0;
    };

    struct Music {
        float intensity = 0, target = 0, level = 0;
        bool on = false;
        int sample = 0, stepIndex = 0;
        float kick = 0, kickPhase = 0, snare = 0, snarePhase = 0, hat = 0;
        float bassFreq = 0, bassPhase = 0, bassEnv = 0, bassLp = 0;
        float leadFreq = 0, leadPhase = 0, leadEnv = 0, leadLp = 0;
        float padPhase[3] = {0, 0, 0}, padLp = 0, noiseLp = 0, hatLp = 0;
        float lfo = 0;
    };

    static const int QUEUE = 256;
    static const int VOICES = 20;

    void push(const Command& c);
    void apply(const Command& c);
    float musicSample(float& right);
    float noise();

    int rate_ = 0;
    std::vector<int16_t> bank_[static_cast<int>(Sfx::Count)];

    Command queue_[QUEUE];
    std::atomic<uint32_t> head_, tail_;

    Voice voices_[VOICES];
    Music music_;
    float sfxVolume_ = 1.0f, musicVolume_ = 0.5f;
    uint32_t seed_ = 0x9E3779B9u;

    // Eco corto para dar sensacion de espacio.
    std::vector<float> echoL_, echoR_;
    int echoPos_ = 0;
};

}
