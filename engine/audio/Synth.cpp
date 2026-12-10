#include "Synth.hpp"

#include <algorithm>
#include <cmath>
#include <functional>

namespace ASCIIEngine {

namespace {

const float TWO_PI = 6.2831853f;

// Ruido blanco determinista: el mismo sonido en cada plataforma y en cada inicio.
struct Noise {
    uint32_t s;
    explicit Noise(uint32_t seed) : s(seed ? seed : 1u) {}

    float next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return static_cast<float>(s & 0xFFFFFF) / 8388607.5f - 1.0f;
    }
};

// Filtro de un polo.
struct Low {
    float y = 0, a = 0.1f;
    Low() {}
    Low(float cutoff, int rate) { set(cutoff, rate); }

    void set(float cutoff, int rate) {
        a = 1.0f - std::exp(-TWO_PI * std::min(cutoff, rate * 0.45f) / rate);
    }

    float run(float x) {
        y += a * (x - y);
        return y;
    }
};

// Envolvente: ataque corto y caida exponencial.
float env(float t, float attack, float decay) {
    float a = attack > 0 ? std::min(1.0f, t / attack) : 1.0f;
    return a * std::exp(-t * decay);
}

float saw(float phase) {
    return 2.0f * (phase - std::floor(phase)) - 1.0f;
}

// Seno con frecuencia que cambia: integra la fase.
struct Osc {
    float phase = 0;

    float sine(float freq, int rate) {
        phase += freq / rate;
        phase -= std::floor(phase);
        return std::sin(phase * TWO_PI);
    }

    float sawtooth(float freq, int rate) {
        phase += freq / rate;
        phase -= std::floor(phase);
        return saw(phase);
    }
};

typedef std::function<float(float t, int i)> Gen;

std::vector<int16_t> make(int rate, float seconds, float peak, const Gen& g) {
    const int n = std::max(1, static_cast<int>(seconds * rate));
    std::vector<float> f(static_cast<size_t>(n));
    float top = 0.0001f;

    for (int i = 0; i < n; ++i) {
        f[i] = g(static_cast<float>(i) / rate, i);
        top = std::max(top, std::fabs(f[i]));
    }

    // Normaliza al nivel pedido y suaviza el final para evitar un "clic".
    std::vector<int16_t> out(static_cast<size_t>(n));
    const int fade = std::min(n, std::max(8, rate / 200));

    for (int i = 0; i < n; ++i) {
        float x = f[i] / top * peak;

        if (i > n - fade)
            x *= static_cast<float>(n - i) / fade;

        out[i] = static_cast<int16_t>(std::max(-1.0f, std::min(1.0f, x)) * 32000.0f);
    }

    return out;
}

// Disparo de arma: chasquido + golpe grave + cola.
std::vector<int16_t> gun(int rate, float seconds, float boom, float crackDecay, float tailLevel,
                         float lowHz, uint32_t seed) {
    Noise n(seed), n2(seed + 7);
    Low crackLp(7000, rate), tailLp(900, rate), tailLp2(500, rate);
    Osc body;

    return make(rate, seconds, 0.95f, [&](float t, int) {
        float crack = crackLp.run(n.next()) * env(t, 0.0005f, crackDecay);
        float freq = lowHz + (lowHz * 3.0f) * std::exp(-t * 40.0f);
        float thump = body.sine(freq, rate) * env(t, 0.001f, 14.0f) * boom;
        float tail = tailLp2.run(tailLp.run(n2.next())) * env(t, 0.004f, 5.5f) * tailLevel;
        return crack * 1.2f + thump + tail * 3.0f;
    });
}

// Pequenos golpes metalicos repartidos en el tiempo (casquillos, mecanismo).
std::vector<int16_t> pings(int rate, float seconds, int count, float low, float high,
                           float decay, uint32_t seed) {
    Noise n(seed);
    std::vector<float> at(static_cast<size_t>(count)), freq(static_cast<size_t>(count)),
        amp(static_cast<size_t>(count));

    for (int k = 0; k < count; ++k) {
        at[k] = (0.2f + 0.8f * (n.next() * 0.5f + 0.5f)) * seconds * 0.8f * (k ? 1.0f : 0.0f);
        freq[k] = low + (high - low) * (n.next() * 0.5f + 0.5f);
        amp[k] = 0.4f + 0.6f * (n.next() * 0.5f + 0.5f);
    }

    return make(rate, seconds, 0.7f, [&](float t, int) {
        float sum = 0;

        for (int k = 0; k < count; ++k) {
            float dt = t - at[k];

            if (dt < 0)
                continue;

            sum += (std::sin(TWO_PI * freq[k] * dt) + 0.5f * std::sin(TWO_PI * freq[k] * 2.76f * dt)) *
                   env(dt, 0.0003f, decay) * amp[k];
        }

        return sum;
    });
}

// Pisada / golpe sordo.
std::vector<int16_t> thud(int rate, float seconds, float freq, float decay, float noiseCut,
                          float noiseLevel, float peak, uint32_t seed) {
    Noise n(seed);
    Low lp(noiseCut, rate);
    Osc o;

    return make(rate, seconds, peak, [&](float t, int) {
        float f = freq * (1.0f + 1.2f * std::exp(-t * 60.0f));
        return o.sine(f, rate) * env(t, 0.002f, decay) +
               lp.run(n.next()) * env(t, 0.001f, decay * 1.6f) * noiseLevel;
    });
}

// Soplido que sube o baja de tono (dash, saltos, cambio de arma).
std::vector<int16_t> whoosh(int rate, float seconds, float from, float to, float peak,
                            float attack, uint32_t seed) {
    Noise n(seed);
    Low a(1000, rate), b(1000, rate), c(1000, rate);

    return make(rate, seconds, peak, [&](float t, int) {
        float u = t / seconds;
        float fc = from * std::pow(to / from, u);
        a.set(fc, rate);
        b.set(fc * 0.35f, rate);
        float x = n.next();
        float band = a.run(x) - b.run(x);
        float shape = std::sin(std::min(1.0f, u) * 3.14159f);
        return band * std::pow(shape, attack);
    });
}

}

std::vector<int16_t> synthesize(Sfx id, int rate) {
    switch (id) {
    case Sfx::Revolver:
        return gun(rate, 0.6f, 0.9f, 55.0f, 0.22f, 55.0f, 11);

    case Sfx::Shotgun:
        return gun(rate, 0.85f, 1.5f, 30.0f, 0.38f, 38.0f, 23);

    case Sfx::Empty:
        return pings(rate, 0.12f, 2, 2500, 3500, 120.0f, 5);

    case Sfx::ReloadEject:
        return pings(rate, 0.35f, 7, 2400, 4600, 55.0f, 31);

    case Sfx::ReloadLoad: {
        Noise n(41);
        Low lp(3000, rate);
        Osc o;
        return make(rate, 0.14f, 0.7f, [&](float t, int) {
            return lp.run(n.next()) * env(t, 0.0004f, 90.0f) +
                   o.sine(950, rate) * env(t, 0.0005f, 60.0f) * 0.6f;
        });
    }

    case Sfx::ReloadClose: {
        Noise n(43);
        Low lp(2500, rate);
        Osc o, p;
        return make(rate, 0.3f, 0.85f, [&](float t, int) {
            return lp.run(n.next()) * env(t, 0.0004f, 70.0f) +
                   o.sine(190, rate) * env(t, 0.001f, 35.0f) * 0.9f +
                   p.sine(1900, rate) * env(t, 0.0005f, 55.0f) * 0.35f;
        });
    }

    case Sfx::SwapOut:
        return whoosh(rate, 0.22f, 500, 2500, 0.5f, 1.0f, 51);

    case Sfx::SwapIn: {
        std::vector<int16_t> w = whoosh(rate, 0.3f, 2500, 600, 0.45f, 1.0f, 53);
        Noise n(57);
        Low lp(3200, rate);
        Osc o;
        const int start = static_cast<int>(0.2f * rate);

        // Un "clac" cuando el arma queda en su sitio.
        for (int i = start; i < static_cast<int>(w.size()); ++i) {
            float t = static_cast<float>(i - start) / rate;
            float x = lp.run(n.next()) * env(t, 0.0004f, 80.0f) + o.sine(700, rate) * env(t, 0.0005f, 50.0f);
            w[i] = static_cast<int16_t>(std::max(-32000.0f, std::min(32000.0f, w[i] + x * 12000.0f)));
        }

        return w;
    }

    case Sfx::Step:
        return thud(rate, 0.16f, 85, 28.0f, 700, 0.5f, 0.75f, 61);

    case Sfx::Jump:
        return whoosh(rate, 0.2f, 400, 1800, 0.45f, 0.7f, 63);

    case Sfx::Land:
        return thud(rate, 0.28f, 70, 16.0f, 500, 0.8f, 0.95f, 65);

    case Sfx::Dash: {
        Osc o;
        std::vector<int16_t> w = whoosh(rate, 0.38f, 350, 3800, 0.9f, 0.6f, 67);

        for (int i = 0; i < static_cast<int>(w.size()); ++i) {
            float t = static_cast<float>(i) / rate;
            float x = o.sine(260.0f * std::exp(-t * 6.0f) + 60, rate) * env(t, 0.004f, 9.0f) * 0.5f;
            w[i] = static_cast<int16_t>(std::max(-32000.0f, std::min(32000.0f, w[i] + x * 14000.0f)));
        }

        return w;
    }

    case Sfx::Slide: {
        Noise n(71);
        Low a(900, rate), b(250, rate);
        return make(rate, 0.35f, 0.5f, [&](float t, int) {
            float x = n.next();
            return (a.run(x) - b.run(x)) * std::min(1.0f, t / 0.03f) * std::exp(-t * 4.0f);
        });
    }

    case Sfx::Slam: {
        Noise n(73), n2(79);
        Low lp(600, rate), lp2(220, rate), crack(6000, rate);
        Osc o;
        return make(rate, 1.0f, 1.0f, [&](float t, int) {
            float boom = o.sine(95.0f * std::exp(-t * 3.5f) + 28.0f, rate) * env(t, 0.003f, 4.0f) * 1.4f;
            float rumble = lp2.run(lp.run(n.next())) * env(t, 0.005f, 3.5f) * 3.0f;
            float snap = crack.run(n2.next()) * env(t, 0.0005f, 60.0f);
            return boom + rumble + snap;
        });
    }

    case Sfx::WallJump: {
        Noise n(81);
        Low lp(2000, rate);
        Osc o;
        return make(rate, 0.2f, 0.7f, [&](float t, int) {
            return lp.run(n.next()) * env(t, 0.0005f, 45.0f) +
                   o.sine(520.0f + 900.0f * t, rate) * env(t, 0.002f, 20.0f) * 0.5f;
        });
    }

    case Sfx::Pad: {
        Osc o, p;
        return make(rate, 0.55f, 0.75f, [&](float t, int) {
            float vibrato = 1.0f + 0.04f * std::sin(TWO_PI * 18.0f * t);
            float f = (180.0f + 700.0f * (1.0f - std::exp(-t * 9.0f))) * vibrato;
            return o.sine(f, rate) * env(t, 0.003f, 6.0f) + p.sine(f * 2.01f, rate) * env(t, 0.003f, 9.0f) * 0.3f;
        });
    }

    case Sfx::HitMarker: {
        Osc o;
        return make(rate, 0.07f, 0.55f, [&](float t, int) {
            return o.sine(2300, rate) * env(t, 0.0004f, 70.0f);
        });
    }

    case Sfx::Hit:
        return thud(rate, 0.2f, 160, 24.0f, 1200, 1.1f, 0.85f, 83);

    case Sfx::Kill: {
        Noise n(89), n2(97);
        Low a(1400, rate), b(300, rate), lp(5000, rate);
        Osc o;
        return make(rate, 0.6f, 1.0f, [&](float t, int) {
            float x = n.next();
            float squelch = (a.run(x) - b.run(x)) * env(t, 0.002f, 9.0f) * 2.0f;
            float boom = o.sine(190.0f * std::exp(-t * 7.0f) + 38.0f, rate) * env(t, 0.002f, 8.0f) * 1.3f;
            float crunch = lp.run(n2.next()) * env(t, 0.0005f, 40.0f);
            return squelch + boom + crunch;
        });
    }

    case Sfx::PlayerHurt: {
        Noise n(101);
        Low lp(500, rate);
        Osc o, p;
        return make(rate, 0.5f, 1.0f, [&](float t, int) {
            return o.sine(110.0f * std::exp(-t * 4.0f) + 45.0f, rate) * env(t, 0.002f, 6.0f) * 1.2f +
                   p.sine(330.0f * std::exp(-t * 5.0f) + 70.0f, rate) * env(t, 0.002f, 8.0f) * 0.4f +
                   lp.run(n.next()) * env(t, 0.001f, 12.0f) * 1.4f;
        });
    }

    case Sfx::Death: {
        Noise n(103);
        Low lp(400, rate);
        Osc o, p;
        return make(rate, 1.8f, 0.9f, [&](float t, int) {
            float f = 220.0f * std::exp(-t * 1.5f) + 30.0f;
            return o.sawtooth(f, rate) * env(t, 0.02f, 1.8f) * 0.5f +
                   p.sine(f * 0.5f, rate) * env(t, 0.02f, 1.2f) +
                   lp.run(n.next()) * env(t, 0.01f, 2.5f) * 0.9f;
        });
    }

    case Sfx::EnemyWindup: {
        // Resoplido de toro: aire grave modulado y un gruñido bajo.
        Noise n(107);
        Low a(700, rate), b(150, rate), g(260, rate);
        Osc o;
        return make(rate, 0.75f, 0.85f, [&](float t, int) {
            float x = n.next();
            float breath = (a.run(x) - b.run(x)) * (0.55f + 0.45f * std::sin(TWO_PI * 11.0f * t));
            float growl = g.run(o.sawtooth(62.0f + 8.0f * std::sin(TWO_PI * 5.0f * t), rate));
            float shape = std::min(1.0f, t / 0.12f) * std::min(1.0f, (0.75f - t) / 0.25f);
            return (breath * 1.6f + growl * 1.2f) * shape;
        });
    }

    case Sfx::EnemyCharge: {
        // Rugido corto y agudo al arrancar la embestida.
        Noise n(109);
        Low a(1800, rate), b(300, rate), g(900, rate);
        Osc o, p;
        return make(rate, 0.8f, 0.95f, [&](float t, int) {
            float f = 105.0f + 90.0f * std::exp(-t * 3.0f) + 6.0f * std::sin(TWO_PI * 30.0f * t);
            float voice = g.run(o.sawtooth(f, rate) + 0.6f * p.sawtooth(f * 1.51f, rate));
            float x = n.next();
            float rasp = (a.run(x) - b.run(x)) * 0.8f;
            return (voice + rasp) * env(t, 0.03f, 3.2f);
        });
    }

    case Sfx::EnemyAttack: {
        Noise n(113);
        Low g(320, rate), a(900, rate), b(200, rate);
        Osc o;
        return make(rate, 0.8f, 0.9f, [&](float t, int) {
            float voice = g.run(o.sawtooth(48.0f + 14.0f * std::exp(-t * 4.0f), rate));
            float x = n.next();
            float rasp = (a.run(x) - b.run(x)) * 0.7f;
            return (voice * 1.6f + rasp) * env(t, 0.06f, 2.6f);
        });
    }

    case Sfx::StepLight:
        return thud(rate, 0.1f, 140, 40.0f, 1800, 0.9f, 0.55f, 127);

    case Sfx::StepHeavy:
        return thud(rate, 0.35f, 52, 11.0f, 400, 0.9f, 0.95f, 131);

    case Sfx::Crash: {
        Noise n(137), n2(139);
        Low lp(1500, rate), lp2(300, rate);
        Osc o;
        std::vector<int16_t> p = pings(rate, 0.7f, 6, 1200, 3000, 22.0f, 149);
        std::vector<int16_t> w = make(rate, 0.7f, 1.0f, [&](float t, int) {
            return lp.run(n.next()) * env(t, 0.0005f, 14.0f) * 1.5f +
                   lp2.run(n2.next()) * env(t, 0.002f, 6.0f) * 2.0f +
                   o.sine(68.0f * std::exp(-t * 3.0f) + 30.0f, rate) * env(t, 0.002f, 6.0f) * 1.3f;
        });

        for (size_t i = 0; i < w.size() && i < p.size(); ++i)
            w[i] = static_cast<int16_t>(std::max(-32000, std::min(32000, w[i] + p[i] / 3)));

        return w;
    }

    case Sfx::Dodge: {
        Osc o, p;
        std::vector<int16_t> w = whoosh(rate, 0.35f, 600, 4500, 0.7f, 0.7f, 151);

        for (int i = 0; i < static_cast<int>(w.size()); ++i) {
            float t = static_cast<float>(i) / rate;
            float x = (o.sine(1760, rate) + 0.4f * p.sine(1760 * 2.76f, rate)) * env(t, 0.001f, 9.0f);
            w[i] = static_cast<int16_t>(std::max(-32000.0f, std::min(32000.0f, w[i] + x * 9000.0f)));
        }

        return w;
    }

    case Sfx::Spawn: {
        Noise n(157);
        Low lp(350, rate), crack(4500, rate);
        Osc o;
        return make(rate, 0.7f, 0.85f, [&](float t, int) {
            float rise = std::min(1.0f, t / 0.35f);
            return o.sine(45.0f + 50.0f * rise, rate) * (0.4f + rise) * env(t, 0.02f, 3.0f) +
                   lp.run(n.next()) * rise * env(t, 0.02f, 3.0f) * 1.5f +
                   crack.run(n.next()) * env(t, 0.0005f, 25.0f) * 0.4f;
        });
    }

    case Sfx::Wave: {
        // Cuerno grave de dos notas.
        Osc a, b, c, d;
        Low lp(1400, rate);
        return make(rate, 1.4f, 0.8f, [&](float t, int) {
            float f = t < 0.55f ? 98.0f : 130.8f;
            float vib = 1.0f + 0.006f * std::sin(TWO_PI * 5.5f * t);
            float x = a.sawtooth(f * vib, rate) + 0.8f * b.sawtooth(f * 1.007f * vib, rate) +
                      0.5f * c.sawtooth(f * 1.5f * vib, rate) + 0.3f * d.sawtooth(f * 0.5f, rate);
            float shape = std::min(1.0f, t / 0.08f) * std::min(1.0f, (1.4f - t) / 0.6f);
            return lp.run(x) * shape;
        });
    }

    case Sfx::Ding: {
        Osc a, b, c;
        return make(rate, 0.9f, 0.7f, [&](float t, int) {
            float f = t < 0.12f ? 784.0f : 1175.0f;
            float local = t < 0.12f ? t : t - 0.12f;
            return (a.sine(f, rate) + 0.35f * b.sine(f * 2.76f, rate) + 0.2f * c.sine(f * 5.4f, rate)) *
                   env(local, 0.001f, t < 0.12f ? 25.0f : 4.5f);
        });
    }

    case Sfx::Punch:
        // Un manotazo: aire cortado, sin golpe.
        return whoosh(rate, 0.17f, 500, 2600, 0.6f, 0.8f, 173);

    case Sfx::PunchHit: {
        // Carne y hueso: golpe sordo + chasquido corto.
        Noise n(179), n2(181);
        Low lp(2200, rate), body(420, rate);
        Osc o;
        return make(rate, 0.28f, 0.95f, [&](float t, int) {
            float thump = o.sine(125.0f * std::exp(-t * 14.0f) + 42.0f, rate) * env(t, 0.001f, 13.0f) * 1.5f;
            float slap = lp.run(n.next()) * env(t, 0.0004f, 38.0f) * 1.3f;
            float flesh = body.run(n2.next()) * env(t, 0.001f, 16.0f) * 1.6f;
            return thump + slap + flesh;
        });
    }

    case Sfx::Grab: {
        // Cuero y tela que se aprietan, con un golpe grave de fondo.
        Noise n(191);
        Low a(900, rate), b(250, rate);
        Osc o;
        return make(rate, 0.3f, 0.8f, [&](float t, int) {
            float x = n.next();
            float rub = (a.run(x) - b.run(x)) * std::sin(std::min(1.0f, t / 0.3f) * 3.14159f) * 2.4f;
            float thud = o.sine(90.0f * std::exp(-t * 9.0f) + 48.0f, rate) * env(t, 0.003f, 12.0f);
            return rub + thud;
        });
    }

    case Sfx::Throw: {
        std::vector<int16_t> w = whoosh(rate, 0.42f, 350, 3200, 0.85f, 0.55f, 193);
        Osc o;

        for (int i = 0; i < static_cast<int>(w.size()); ++i) {
            float t = static_cast<float>(i) / rate;
            float x = o.sine(70.0f * std::exp(-t * 8.0f) + 38.0f, rate) * env(t, 0.002f, 9.0f);
            w[i] = static_cast<int16_t>(std::max(-32000.0f, std::min(32000.0f, w[i] + x * 12000.0f)));
        }

        return w;
    }

    case Sfx::Pickup: {
        // Cling de monedas: dos notas rapidas y brillantes.
        Osc a, b, c;
        return make(rate, 0.42f, 0.7f, [&](float t, int) {
            const bool first = t < 0.07f;
            const float f = first ? 1318.5f : 1975.5f;
            const float local = first ? t : t - 0.07f;
            return (a.sine(f, rate) + 0.45f * b.sine(f * 2.76f, rate) + 0.25f * c.sine(f * 5.4f, rate)) *
                   env(local, 0.0005f, first ? 40.0f : 9.0f);
        });
    }

    case Sfx::Hop: {
        // Muñeco relleno de paja: golpe blando y un "boing" de resorte.
        Noise n(197);
        Low lp(700, rate);
        Osc o;
        return make(rate, 0.26f, 0.8f, [&](float t, int) {
            float boing = o.sine(210.0f + 90.0f * std::sin(TWO_PI * 11.0f * t) * std::exp(-t * 9.0f), rate) *
                          env(t, 0.004f, 11.0f) * 0.7f;
            float flump = lp.run(n.next()) * env(t, 0.001f, 22.0f) * 1.6f;
            return boing + flump;
        });
    }

    case Sfx::Roar: {
        // Rugido del jefe: muy grave, con vibracion y aire rasgado.
        Noise n(211);
        Low body(420, rate), a(2200, rate), b(260, rate), g(700, rate);
        Osc o, p, q;
        return make(rate, 1.7f, 1.0f, [&](float t, int) {
            const float rise = std::min(1.0f, t / 0.25f);
            const float f = 62.0f + 38.0f * rise - 20.0f * std::max(0.0f, (t - 0.9f) / 0.8f) +
                            5.0f * std::sin(TWO_PI * 24.0f * t);
            float voice = body.run(o.sawtooth(f, rate) + 0.7f * p.sawtooth(f * 1.99f, rate) +
                                   0.5f * q.sawtooth(f * 0.5f, rate));
            float x = n.next();
            float rasp = (a.run(x) - b.run(x)) * 0.9f;
            return g.run(voice * 1.5f + rasp) * env(t, 0.05f, 1.5f) * 1.8f;
        });
    }

    case Sfx::Shockwave: {
        // Golpe sordo que se expande: pisotón + barrido grave + polvo.
        Noise n(223);
        Low lp(500, rate), rumble(120, rate);
        Osc o;
        return make(rate, 1.1f, 1.0f, [&](float t, int) {
            const float thump = o.sine(58.0f * std::exp(-t * 2.4f) + 24.0f, rate) * env(t, 0.002f, 4.5f) * 2.2f;
            const float dust = lp.run(n.next()) * env(t, 0.01f, 5.0f) * 1.4f;
            const float low = rumble.run(n.next()) * env(t, 0.1f, 2.2f) * 3.0f;
            return thump + dust + low;
        });
    }

    case Sfx::Gate: {
        // Reja de hierro que cae o sube: cadena metalica y golpe.
        Noise n(227);
        Low lp(1500, rate), hp(180, rate);
        Osc a, b;
        return make(rate, 1.0f, 0.9f, [&](float t, int) {
            const float rattle = (lp.run(n.next()) - hp.run(n.next())) *
                                 (0.5f + 0.5f * std::sin(TWO_PI * 38.0f * t)) * env(t, 0.01f, 2.8f);
            const float hit = t > 0.55f ? (a.sine(95.0f, rate) + 0.5f * b.sine(310.0f, rate)) *
                                              env(t - 0.55f, 0.001f, 9.0f) * 1.6f : 0.0f;
            return rattle * 0.9f + hit;
        });
    }

    case Sfx::Fanfare: {
        // Trompeta corta de plaza de toros: tres notas ascendentes.
        Noise n(229);
        Low lp(2600, rate);
        Osc a, b;
        return make(rate, 1.6f, 0.8f, [&](float t, int) {
            static const float notes[4] = {392.0f, 523.3f, 659.3f, 784.0f};
            static const float starts[4] = {0.0f, 0.22f, 0.44f, 0.72f};
            int k = 0;

            for (int i = 0; i < 4; ++i)
                if (t >= starts[i])
                    k = i;

            const float local = t - starts[k];
            const float len = k == 3 ? 0.85f : 0.2f;
            const float gate = local < len ? env(local, 0.012f, k == 3 ? 2.2f : 5.0f) : 0.0f;
            const float f = notes[k] * (1.0f + 0.004f * std::sin(TWO_PI * 6.0f * t));
            const float tone = lp.run(a.sawtooth(f, rate) + 0.5f * b.sawtooth(f * 2.0f, rate));
            return tone * gate + n.next() * 0.01f * gate;
        });
    }

    case Sfx::Bell: {
        // Campana: parciales inarmonicos que se apagan despacio.
        Osc a, b, c, d;
        return make(rate, 1.4f, 0.8f, [&](float t, int) {
            return (a.sine(660.0f, rate) + 0.6f * b.sine(1584.0f, rate) +
                    0.4f * c.sine(1980.0f, rate) + 0.25f * d.sine(2970.0f, rate)) *
                   env(t, 0.001f, 3.0f);
        });
    }

    case Sfx::Count:
        break;
    }

    return std::vector<int16_t>(1, 0);
}

}
