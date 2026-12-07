#include "Audio.hpp"

#include <algorithm>
#include <cmath>

#include "Synth.hpp"

namespace ASCIIEngine {

namespace {

const float PI_F = 3.14159265f;

float clamp01(float x) {
    return x < 0 ? 0.0f : (x > 1 ? 1.0f : x);
}

float ramp(float value, float lo, float hi) {
    return clamp01((value - lo) / (hi - lo));
}

float noteHz(float semitonesFromE1) {
    return 41.2034f * std::pow(2.0f, semitonesFromE1 / 12.0f);
}

// Saturacion suave: nunca pasa de +-1 y no suena a recorte duro.
float softClip(float x) {
    if (x > 3.0f) x = 3.0f;
    if (x < -3.0f) x = -3.0f;
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

// Musica: E frigio, 146 BPM, cuatro compases que se repiten.
const float BPM = 146.0f;
const int ROOTS[4] = {0, 0, 1, -2};                 // E E F D
const int BASS[16] = {1, 0, 1, 0, 0, 1, 0, 2, 1, 0, 1, 0, 0, 1, 2, 0};
const int ARP[4] = {12, 15, 19, 15};                // fundamental, 3a menor, 5a, 3a

}

Audio::Audio() : head_(0), tail_(0) {}

bool Audio::init(int sampleRate) {
    rate_ = 0;

    for (std::vector<int16_t>& b : bank_)
        b.clear();

    if (sampleRate < 8000)
        return false;

    for (int i = 0; i < static_cast<int>(Sfx::Count); ++i)
        bank_[i] = synthesize(static_cast<Sfx>(i), sampleRate);

    echoL_.assign(static_cast<size_t>(sampleRate * 0.11f), 0.0f);
    echoR_.assign(static_cast<size_t>(sampleRate * 0.083f), 0.0f);
    echoPos_ = 0;

    head_.store(0);
    tail_.store(0);

    for (Voice& v : voices_)
        v = Voice();

    music_ = Music();
    rate_ = sampleRate;
    return true;
}

int Audio::sampleLength(Sfx id) const {
    return static_cast<int>(bank_[static_cast<int>(id)].size());
}

int Audio::activeVoices() const {
    int n = 0;

    for (const Voice& v : voices_)
        n += v.data != nullptr;

    return n;
}

void Audio::push(const Command& c) {
    const uint32_t head = head_.load(std::memory_order_relaxed);
    const uint32_t tail = tail_.load(std::memory_order_acquire);

    if (head - tail >= static_cast<uint32_t>(QUEUE))
        return;                              // cola llena: se pierde el sonido, no se bloquea

    queue_[head % QUEUE] = c;
    head_.store(head + 1, std::memory_order_release);
}

void Audio::play(Sfx id, float volume, float pan, float pitch) {
    if (rate_ <= 0 || id >= Sfx::Count)
        return;

    Command c;
    c.kind = 1;
    c.id = id;
    c.a = volume;
    c.b = pan;
    c.c = pitch;
    push(c);
}

void Audio::setMusic(float intensity, bool on) {
    if (rate_ <= 0)
        return;

    Command c;
    c.kind = 2;
    c.a = intensity;
    c.on = on;
    push(c);
}

void Audio::setVolumes(float sfx, float music) {
    Command c;
    c.kind = 3;
    c.a = sfx;
    c.b = music;
    push(c);
}

void Audio::apply(const Command& c) {
    if (c.kind == 1) {
        const std::vector<int16_t>& data = bank_[static_cast<int>(c.id)];

        if (data.size() < 2)
            return;

        Voice* slot = nullptr;
        float least = 1e30f;

        for (Voice& v : voices_) {
            if (!v.data) {
                slot = &v;
                break;
            }

            const float remaining = (v.length - v.position) / v.step;

            if (remaining < least) {
                least = remaining;
                slot = &v;
            }
        }

        const float pan = std::max(-1.0f, std::min(1.0f, c.b));
        const float angle = (pan + 1.0f) * PI_F * 0.25f;
        const float volume = std::max(0.0f, std::min(2.0f, c.a));
        slot->data = data.data();
        slot->length = static_cast<int>(data.size());
        slot->position = 0;
        slot->step = std::max(0.25f, std::min(4.0f, c.c));
        slot->left = std::cos(angle) * 1.25f * volume;
        slot->right = std::sin(angle) * 1.25f * volume;
    } else if (c.kind == 2) {
        music_.target = clamp01(c.a);
        music_.on = c.on;
    } else if (c.kind == 3) {
        sfxVolume_ = std::max(0.0f, std::min(1.5f, c.a));
        musicVolume_ = std::max(0.0f, std::min(1.5f, c.b));
    }
}

float Audio::noise() {
    seed_ ^= seed_ << 13;
    seed_ ^= seed_ >> 17;
    seed_ ^= seed_ << 5;
    return static_cast<float>(seed_ & 0xFFFFFF) / 8388607.5f - 1.0f;
}

float Audio::musicSample(float& right) {
    Music& m = music_;
    const float stepLength = rate_ * 60.0f / BPM / 4.0f;

    // La intensidad y el volumen general cambian despacio (sin saltos).
    m.intensity += (m.target - m.intensity) * (1.0f / (rate_ * 1.2f));
    m.level += ((m.on ? 1.0f : 0.0f) - m.level) * (1.0f / (rate_ * 0.8f));

    if (m.level < 0.001f) {
        right = 0;
        return 0;
    }

    const float i = m.intensity;

    if (m.sample <= 0) {
        m.sample += static_cast<int>(stepLength);
        const int step = m.stepIndex & 63;
        const int bar = step >> 4, s = step & 15;
        const int root = ROOTS[bar];
        m.stepIndex = (m.stepIndex + 1) & 63;

        if (s % 4 == 0 || (s == 10 && i > 0.85f))
            m.kick = 1.0f, m.kickPhase = 0;

        if ((s == 4 || s == 12) && i > 0.5f)
            m.snare = 1.0f, m.snarePhase = 0;

        if ((s % 2 == 0 && i > 0.35f) || (i > 0.8f && s % 2 == 1))
            m.hat = (s % 4 == 2) ? 1.0f : 0.55f;

        if (BASS[s] && i > 0.12f) {
            m.bassFreq = noteHz(12.0f + root + (BASS[s] == 2 ? 12 : 0));
            m.bassEnv = 1.0f;
        }

        if (s % 2 == 0 && i > 0.72f) {
            const int note = ARP[(s / 2 + bar) % 4] + (bar == 2 && s >= 8 ? -1 : 0);
            m.leadFreq = noteHz(24.0f + root + note);
            m.leadEnv = 1.0f;
        }

        // Los acordes del colchon cambian con cada compas.
        if (s == 0) {
            const float k = std::pow(2.0f, root / 12.0f);
            m.lfo = k;
        }
    }

    --m.sample;

    const float dt = 1.0f / rate_;
    float out = 0;

    // Bombo
    if (m.kick > 0.002f) {
        const float f = 48.0f + 110.0f * m.kick * m.kick * m.kick;
        m.kickPhase += f * dt;
        out += std::sin(m.kickPhase * 2.0f * PI_F) * m.kick * 0.95f;
        m.kick *= 1.0f - 9.5f * dt;
    }

    // Caja
    if (m.snare > 0.002f) {
        m.snarePhase += 185.0f * dt;
        out += (noise() * 0.65f + std::sin(m.snarePhase * 2.0f * PI_F) * 0.5f) * m.snare * 0.55f;
        m.snare *= 1.0f - 16.0f * dt;
    }

    // Platillo cerrado: ruido sin graves
    if (m.hat > 0.002f) {
        const float x = noise();
        m.hatLp += 0.45f * (x - m.hatLp);
        out += (x - m.hatLp) * m.hat * 0.22f;
        m.hat *= 1.0f - 55.0f * dt;
    }

    // Bajo: sierra con filtro mas la octava inferior
    if (m.bassEnv > 0.002f) {
        m.bassPhase += m.bassFreq * dt;
        m.bassPhase -= std::floor(m.bassPhase);
        const float saw = 2.0f * m.bassPhase - 1.0f;
        const float cutoff = 0.05f + 0.12f * m.bassEnv + 0.05f * i;
        m.bassLp += cutoff * (saw - m.bassLp);
        out += (m.bassLp * 0.9f + std::sin(m.bassPhase * 2.0f * PI_F) * 0.5f) * m.bassEnv * 0.55f;
        m.bassEnv *= 1.0f - 4.0f * dt;
    }

    // Melodia: onda cuadrada suave
    if (m.leadEnv > 0.002f) {
        m.leadPhase += m.leadFreq * dt;
        m.leadPhase -= std::floor(m.leadPhase);
        const float sq = m.leadPhase < 0.38f ? 1.0f : -1.0f;
        m.leadLp += 0.22f * (sq - m.leadLp);
        out += m.leadLp * m.leadEnv * 0.2f * ramp(i, 0.72f, 0.9f);
        m.leadEnv *= 1.0f - 7.0f * dt;
    }

    // Colchon: tres sierras lentas, graves, que respiran
    {
        const float k = m.lfo > 0 ? m.lfo : 1.0f;
        float pad = 0;
        const float base[3] = {82.41f, 123.47f, 164.81f};

        for (int n = 0; n < 3; ++n) {
            m.padPhase[n] += base[n] * k * (1.0f + 0.003f * (n - 1)) * dt;
            m.padPhase[n] -= std::floor(m.padPhase[n]);
            pad += 2.0f * m.padPhase[n] - 1.0f;
        }

        m.padLp += (0.03f + 0.04f * i) * (pad * 0.33f - m.padLp);
        out += m.padLp * (0.5f + 0.25f * std::sin(m.sample * 0.00012f));
    }

    // Mas intensidad = mas saturacion (suena mas agresiva)
    const float drive = 1.0f + 1.2f * i;
    out = softClip(out * drive) / (0.9f + 0.4f * i);
    right = out * m.level;
    return out * m.level;
}

void Audio::render(int16_t* out, int frames) {
    if (rate_ <= 0) {
        for (int i = 0; i < frames * 2; ++i)
            out[i] = 0;

        return;
    }

    // Ordenes pendientes del juego.
    uint32_t tail = tail_.load(std::memory_order_relaxed);
    const uint32_t head = head_.load(std::memory_order_acquire);

    while (tail != head) {
        apply(queue_[tail % QUEUE]);
        ++tail;
    }

    tail_.store(tail, std::memory_order_release);

    const int echoLengthL = static_cast<int>(echoL_.size());
    const int echoLengthR = static_cast<int>(echoR_.size());

    for (int f = 0; f < frames; ++f) {
        float l = 0, r = 0;

        for (Voice& v : voices_) {
            if (!v.data)
                continue;

            const int index = static_cast<int>(v.position);

            if (index + 1 >= v.length) {
                v.data = nullptr;
                continue;
            }

            const float frac = v.position - index;
            const float s = (v.data[index] * (1.0f - frac) + v.data[index + 1] * frac) * (1.0f / 32768.0f);
            l += s * v.left;
            r += s * v.right;
            v.position += v.step;
        }

        l *= sfxVolume_;
        r *= sfxVolume_;

        // Eco cruzado, suave: da sensacion de sala sin costar casi nada.
        const int pl = echoPos_ % echoLengthL, pr = echoPos_ % echoLengthR;
        const float el = echoL_[pl], er = echoR_[pr];
        echoL_[pl] = l * 0.22f + er * 0.3f;
        echoR_[pr] = r * 0.22f + el * 0.3f;
        l += el * 0.5f;
        r += er * 0.5f;
        ++echoPos_;

        float mr = 0;
        const float ml = musicSample(mr) * musicVolume_;
        mr *= musicVolume_;

        // El colchon va un poco abierto en estereo gracias al eco cruzado.
        l = softClip(l + ml + er * 0.08f * (ml != 0));
        r = softClip(r + mr + el * 0.08f * (ml != 0));

        out[f * 2] = static_cast<int16_t>(l * 31000.0f);
        out[f * 2 + 1] = static_cast<int16_t>(r * 31000.0f);
    }
}

}
