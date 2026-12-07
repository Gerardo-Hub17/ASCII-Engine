// Pruebas sin dependencias. Uso: ascii_tests <carpeta assets>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <string>
#include <vector>

#include "Game.hpp"
#include "Navigation.hpp"
#include "core/Settings.hpp"
#include "audio/Audio.hpp"
#include "assets/Animation.hpp"
#include "assets/Tutorial.hpp"
#include "core/Engine.hpp"
#include "math/Matrix4.hpp"

using namespace ASCIIEngine;

static int failures = 0;

#define CHECK(cond) \
    do { \
        if (!(cond)) { \
            std::printf("FALLO %s:%d  %s\n", __FILE__, __LINE__, #cond); \
            ++failures; \
        } \
    } while (0)

int main(int argc, char** argv) {
    DirectoryFileSystem files(argc > 1 ? argv[1] : "assets");

    // Matrices column-major: primero escala y despues traslada.
    Vector3 p = (Matrix4::translation({1, 2, 3}) * Matrix4::scale(2)).transformPoint({1, 1, 1});
    CHECK(std::fabs(p.x - 3) < 1e-5f && std::fabs(p.y - 4) < 1e-5f && std::fabs(p.z - 5) < 1e-5f);

    // El depth buffer respeta el orden y el recorte cercano no revienta.
    Framebuffer fb(32, 32);
    Rasterizer r;
    r.fog.enabled = false;
    Surface s;
    s.doubleSided = true;

    auto tri = [&](float z, Vector3 color) {
        RasterVertex a, b, c;
        a.view = {-10, -10, z};
        b.view = {10, -10, z};
        c.view = {0, 10, z};
        a.color = b.color = c.color = color;
        r.drawTriangle(fb, a, b, c, s, 2);
    };

    tri(-2, {1, 0, 0});
    tri(-5, {0, 1, 0});
    CHECK(fb.getPixel(16, 16).r == 255 && fb.getPixel(16, 16).g == 0);

    RasterVertex a, b, c;
    a.view = {-1, -1, 1};
    b.view = {1, -1, -3};
    c.view = {0, 1, -3};
    r.drawTriangle(fb, a, b, c, s, 2);

    // Formatos mal escritos devuelven error en vez de fallar.
    FontLibrary bad;
    std::string error;
    CHECK(!bad.parse("hola", "mala", error));
    CHECK(!bad.parse("AEFONT 1 8 12\ng 20 fff\n", "mala", error));

    // Animaciones y tutoriales mal escritos devuelven error.
    Animation badAnim;
    CHECK(!badAnim.parse("hola", "mala.aeanim", error));
    CHECK(!badAnim.parse("AEANIM 1\nclip walk loop 1\n  key 0 nada 0 0 0 0 0 0\n", "mala.aeanim", error));
    TutorialScript badTutorial;
    CHECK(!badTutorial.parse("hola", "malo.aetut", error));
    CHECK(!badTutorial.parse("AETUT 1\nstep a\ngoal volar 3\n", "malo.aetut", error));
    CHECK(!badTutorial.parse("AETUT 1\ntitle sin paso\n", "malo.aetut", error));

    {
        std::string text;
        Animation anim;
        CHECK(files.read("models/revolver.aeanim", text));
        CHECK(anim.parse(text, "revolver.aeanim", error));
        CHECK(anim.findClip("reload") >= 0 && anim.findClip("swap_in") >= 0 &&
              anim.findClip("swap_out") >= 0 && anim.findClip("fire") >= 0);
        Pose pose;
        std::vector<Matrix4> mats;
        anim.sample(anim.findClip("reload"), 0.5f, pose);
        anim.matrices(pose, mats);
        CHECK(mats.size() == anim.parts.size());

        // Todas las matrices deben ser finitas.
        for (const Matrix4& m : mats)
            for (float v : m.m)
                CHECK(std::isfinite(v));
    }

    // Un mapa que pide un tutorial con enemigos inexistentes falla al cargar.
    {
        struct Patched : FileSystem {
            const FileSystem& base;
            explicit Patched(const FileSystem& b) : base(b) {}
            bool read(const std::string& path, std::string& out) const override {
                if (path != "tutorials/basico.aetut")
                    return base.read(path, out);
                out = "AETUT 1\nstep a\nspawn fantasma 0 0 0\ngoal kill 1\n";
                return true;
            }
        } patched(files);

        Engine bad;
        EngineConfig c;
        CHECK(!bad.init(patched, c, error));
        CHECK(error.find("fantasma") != std::string::npos);
    }

    Engine engine;
    EngineConfig config;
    config.map = "maps/no_existe.aemap";
    CHECK(!engine.init(files, config, error));

    config.map = "maps/arena.aemap";
    if (!engine.init(files, config, error)) {
        std::printf("No se pudo iniciar: %s\n", error.c_str());
        return 1;
    }

    const CellBuffer& cells = engine.render();
    int used = 0, colored = 0;
    bool fontsUsed[32] = {};

    for (const Cell& cell : cells.cells) {
        CHECK(cell.glyph < engine.fonts().glyphCount());
        if (cell.glyph == 0)
            continue;
        ++used;
        if (cell.fg.r != cell.fg.g || cell.fg.g != cell.fg.b)
            ++colored;
        for (int i = 0; i < engine.fonts().count(); ++i)
            if (cell.glyph >= engine.fonts().font(i).base)
                fontsUsed[i] = cell.glyph < engine.fonts().font(i).base +
                                   engine.fonts().font(i).glyphs.size() || fontsUsed[i];
    }

    int families = 0;
    for (bool u : fontsUsed)
        families += u;

    std::printf("celdas con caracter %d, a color %d, tipografias visibles %d\n",
                used, colored, families);
    CHECK(used > static_cast<int>(cells.cells.size()) / 3);
    CHECK(colored > used / 2);
    CHECK(families >= 4);

    // --- Bot: completa el tutorial entero siguiendo los objetivos del archivo ---
    {
        std::string text;
        TutorialScript script;
        CHECK(files.read("tutorials/basico.aetut", text));
        CHECK(script.parse(text, "basico.aetut", error));
        Game& game = engine.game();
        CHECK(game.tutorialActive());
        CHECK(game.tutorialSteps() == static_cast<int>(script.steps.size()));

        const float dt = 1.0f / 60.0f;
        int frame = 0, stepFrames = 0, lastStep = 0, maxEnemies = 0;
        bool sawSwapAnim = false, sawReload = false;

        while (game.tutorialActive() && frame < 60 * 400) {
            const int step = game.tutorialStep();
            CHECK(step >= 0 && step < static_cast<int>(script.steps.size()));

            if (step != lastStep) {
                lastStep = step;
                stepFrames = 0;
            }

            if (++stepFrames > 60 * 45) {
                std::printf("FALLO el paso %d (%s) no avanza\n", step, script.steps[step].id.c_str());
                ++failures;
                break;
            }

            const TutorialStep& st = script.steps[step];
            InputState bot;
            const int k = stepFrames;

            switch (st.goal) {
            case GoalKind::Wait: break;
            case GoalKind::Move:
                bot.moveY = 1;
                bot.turn = (k % 120) < 20 ? 0.05f : 0.0f;
                break;
            case GoalKind::Look: bot.turn = 0.05f; break;
            case GoalKind::Jump: bot.jump = (k % 45) == 1; break;
            case GoalKind::Dash: bot.moveY = 1; bot.dash = (k % 50) == 1; break;
            case GoalKind::Slide: bot.moveY = 1; bot.slide = (k % 70) > 20 && (k % 70) < 26; break;
            case GoalKind::Slam:
                bot.jump = (k % 90) == 1;
                bot.slide = (k % 90) > 25 && (k % 90) < 60;
                break;
            case GoalKind::WallJump: bot.moveY = 1; bot.jump = (k % 20) == 1; break;
            case GoalKind::Pad:
                if (k == 1)
                    game.debugPlace({-7, 0, 0}, 1.5708f, 0);
                bot.moveY = 1;
                break;
            case GoalKind::Fire: bot.fire = (k % 30) < 2; break;
            case GoalKind::Reload: bot.reload = k == 5; break;
            case GoalKind::Swap: bot.swap = (k % 80) == 1; break;
            case GoalKind::Kill: {
                // El jugador venia de un trampolin: vuelve al suelo abierto.
                if (k == 1)
                    game.debugPlace({0, 0, 12}, 0, 0);

                std::vector<Vector3> list = game.enemyPositions();
                maxEnemies = std::max(maxEnemies, static_cast<int>(list.size()));

                for (const Vector3& e : list) {
                    if (e.y > 3.0f && getenv("BOTDBG"))
                        std::printf("  enemigo en el aire: %.1f,%.1f,%.1f\n", e.x, e.y, e.z);
                    CHECK(e.y < 3.0f);
                }

                if (!list.empty()) {
                    const Vector3 me = game.position();
                    size_t best = 0;

                    for (size_t i = 1; i < list.size(); ++i)
                        if ((list[i] - me).length() < (list[best] - me).length())
                            best = i;

                    Vector3 d = list[best] + Vector3(0, 1.0f, 0) - (me + Vector3(0, 1.55f, 0));
                    float flat = std::sqrt(d.x * d.x + d.z * d.z);
                    game.debugPlace(me, std::atan2(-d.x, -d.z), std::atan2(d.y, flat));
                    bot.fire = true;
                    if (getenv("BOTDBG") && k % 60 == 0)
                        std::printf("  paso %d k=%d me=%.1f,%.1f,%.1f enemigo=%.1f,%.1f,%.1f hp=%.0f ammo=%d\n", step, k, me.x, me.y, me.z, list[best].x, list[best].y, list[best].z, game.health(), game.ammo());
                }
                break;
            }
            }

            sawReload = sawReload || game.reloading();
            engine.update(bot, dt);
            const Vector3& pos = game.position();
            CHECK(pos.y > -0.1f && std::fabs(pos.x) < 20.1f && std::fabs(pos.z) < 20.1f);
            CHECK(std::isfinite(pos.x) && std::isfinite(pos.y) && std::isfinite(pos.z));
            ++frame;

            if (frame % 20 == 0)
                engine.render();

            if (failures)
                break;
        }

        (void)sawSwapAnim;
        std::printf("tutorial completado en %.1f s simulados, bajas %d, max enemigos %d\n",
                    frame / 60.0f, game.kills(), maxEnemies);
        CHECK(!game.tutorialActive());
        CHECK(sawReload);
        CHECK(game.kills() >= 2);
        CHECK(maxEnemies >= 1);
        CHECK(game.stats().reloads >= 1 && game.stats().swaps >= 1 && game.stats().dashes >= 1);
        CHECK(game.stats().slams >= 1 && game.stats().pads >= 1);

        // Pasados unos segundos empieza la primera oleada.
        InputState idle;
        for (int i = 0; i < 60 * 4; ++i)
            engine.update(idle, dt);
        CHECK(game.wave() >= 1 && game.enemiesAlive() > 0);
        engine.render();
    }

    // ---------------- Navegacion: los enemigos encuentran camino siempre ----------------
    {
        Level level;
        FontLibrary navFonts;
        CHECK(level.load(files, navFonts, "maps/arena.aemap", error));
        Navigation nav;
        nav.build(level.solids, 0.78f, 1.15f, 1.8f);
        CHECK(nav.freeCells() > 500);

        const float targets[4][2] = {{0, 15}, {-12, -12}, {14, 0}, {0, -17}};
        int tried = 0, failed = 0, blockedSteps = 0;

        for (const auto& t : targets) {
            Vector3 target(t[0], 0, t[1]);
            nav.update(target, 1.0f);

            // Desde una malla de puntos de toda la arena, siguiendo solo steer().
            for (float x = -19; x <= 19; x += 2.3f) {
                for (float z = -19; z <= 19; z += 2.3f) {
                    if (!nav.walkable(x, z) || nav.distanceTo(Vector3(x, 0, z)) < 0)
                        continue;

                    ++tried;
                    Vector3 p(x, 0, z);
                    bool arrived = false;

                    for (int step = 0; step < 500 && !arrived; ++step) {
                        Vector3 d = nav.steer(p);
                        p = p + d * 0.2f;
                        // Rozar una esquina por unos centimetros no cuenta: el cuerpo real
                        // ya lleva margen extra. Entrar de verdad en un bloque, si.
                        const float m = 0.15f;
                        const bool deep = !nav.walkable(p.x, p.z) && !nav.walkable(p.x + m, p.z) &&
                                          !nav.walkable(p.x - m, p.z) && !nav.walkable(p.x, p.z + m) &&
                                          !nav.walkable(p.x, p.z - m);

                        if (deep) {
                            ++blockedSteps;
                            if (blockedSteps <= 5)
                                std::printf("  bloqueado en (%.2f,%.2f) desde (%.1f,%.1f) hacia (%.0f,%.0f) paso %d\n",
                                            p.x, p.z, x, z, t[0], t[1], step);
                        }
                        arrived = (p - target).length() < 1.6f;
                    }

                    failed += !arrived;
                }
            }
        }

        std::printf("navegacion: %d recorridos, %d fallidos, %d pasos en celdas bloqueadas\n",
                    tried, failed, blockedSteps);
        CHECK(tried > 300);
        CHECK(failed == 0);
        CHECK(blockedSteps == 0);

        // Rodea el obelisco central en vez de chocar con el.
        nav.update(Vector3(0, 0, 8), 1.0f);
        Vector3 d = nav.steer(Vector3(0, 0, -6));
        CHECK(d.length() > 0.9f);
    }

    // En la partida real tambien llegan hasta el jugador (todos los tipos, muchos puntos de salida).
    {
        int reached = 0, total = 0;

        const float starts[][2] = {{-17, -17}, {17, -17}, {-17, 17}, {17, 17}, {0, -17},
                                   {-6, -6}, {6, -6}, {-15, 0}, {15, 0}, {0, 8}};

        for (const char* type : {"husk", "brute"}) {
            for (const auto& st : starts) {
                Engine e2;
                EngineConfig c2;
                c2.tutorial = false;
                CHECK(e2.init(files, c2, error));
                Game& g2 = e2.game();
                g2.debugPlace({0, 0, 15}, 0, 0);
                g2.debugSpawn(type, {st[0], 0, st[1]}, true);
                float best = 1e9f;
                InputState idle;

                for (int i = 0; i < 60 * 25 && g2.health() > 0; ++i) {
                    e2.update(idle, 1.0f / 60.0f);

                    for (const Vector3& p : g2.enemyPositions())
                        best = std::min(best, (p - g2.position()).length());
                }

                ++total;
                reached += best < 3.2f;
            }
        }

        std::printf("llegada a la partida: %d de %d\n", reached, total);
        CHECK(reached >= total - 1);
    }

    // ---------------- Embestida del Husk ----------------
    {
        auto runCharge = [&](int mode, int& states, float& healthAfter, float& peakSpeed,
                             float& windupSpeed) {
            Engine e2;
            EngineConfig c2;
            c2.tutorial = false;
            e2.init(files, c2, error);
            Game& g2 = e2.game();
            g2.debugPlace({0, 0, 15}, 0, 0);
            const int id = g2.debugSpawn("husk", {0, 0, 7.5f}, true);
            Vector3 last = g2.enemyPositions()[0];
            int lastState = -1;
            states = 0;
            peakSpeed = windupSpeed = 0;
            healthAfter = 100;
            InputState in;
            bool moved = false;

            for (int i = 0; i < 60 * 12; ++i) {
                in = InputState();
                int st = g2.debugEnemyState(id);

                // mode 1: se aparta de lado justo cuando empieza la embestida
                if (mode == 1 && st == 4 && !moved) {
                    g2.debugPlace({g2.position().x + 4.0f, 0, g2.position().z}, 0, 0);
                    moved = true;
                }

                // mode 2: esquiva con el dash cuando la embestida esta cerca
                if (mode == 2 && st == 4) {
                    float d = (g2.enemyPositions()[0] - g2.position()).length();
                    in.dash = d < 3.5f && !moved;
                    in.moveX = 1;
                    moved = moved || in.dash;
                }

                e2.update(in, 1.0f / 60.0f);

                st = g2.debugEnemyState(id);
                Vector3 now = g2.enemyPositions()[0];
                float speed = Vector3(now.x - last.x, 0, now.z - last.z).length() * 60.0f;
                last = now;

                if (st == 3) windupSpeed = speed;   // al final de la preparacion debe estar quieto
                if (st == 4) peakSpeed = std::max(peakSpeed, speed);

                if (st != lastState && lastState != -1)
                    states |= 1 << st;

                lastState = st;
                healthAfter = g2.health();

                if (st == 5)
                    break;   // solo se juzga la primera embestida

                if (g2.health() <= 0)
                    break;
            }
        };

        int states = 0;
        float health = 0, peak = 0, windup = 0;

        // Sin esquivar: pasa por Windup (3), Charge (4) y Recover (5), y la lanza duele.
        runCharge(0, states, health, peak, windup);
        std::printf("embestida: estados=%d vida=%.0f velocidad max=%.1f en preparacion=%.2f\n",
                    states, health, peak, windup);
        CHECK((states & (1 << 3)) && (states & (1 << 4)));
        CHECK(peak > 11.0f);       // la embestida es mucho mas rapida que correr (5.6)
        CHECK(windup < 1.0f);      // en la preparacion esta casi quieto
        CHECK(health < 100.0f);

        // Apartandose de lado cuando arranca: no toca (como esquivar a un toro).
        runCharge(1, states, health, peak, windup);
        CHECK(states & (1 << 4));
        CHECK(health > 99.0f);

        // El dash da invulnerabilidad.
        runCharge(2, states, health, peak, windup);
        CHECK(states & (1 << 4));
        CHECK(health > 99.0f);
    }

    // ---------------- Sonido ----------------
    {
        Audio audio;
        CHECK(!audio.init(0));
        CHECK(!audio.ready());
        CHECK(audio.init(22050));
        CHECK(audio.ready());

        for (int i = 0; i < static_cast<int>(Sfx::Count); ++i) {
            const std::vector<int16_t>& smp = audio.sample(static_cast<Sfx>(i));
            CHECK(smp.size() > 400);

            long long sum = 0;
            int peak = 0;

            for (int16_t v : smp) {
                peak = std::max(peak, std::abs(static_cast<int>(v)));
                sum += v;
            }

            // Nivel razonable, sin saturar y sin componente continua.
            CHECK(peak > 6000 && peak < 32700);
            CHECK(std::llabs(sum) / static_cast<long long>(smp.size()) < peak / 8);
            CHECK(smp.front() == 0 || std::abs(static_cast<int>(smp.front())) < 4000);
            CHECK(std::abs(static_cast<int>(smp.back())) < 600);
        }

        // Mezcla: muchos sonidos a la vez no revientan ni pasan de 16 bits.
        std::vector<int16_t> out(2048 * 2);

        for (int i = 0; i < 100; ++i)
            audio.play(static_cast<Sfx>(i % static_cast<int>(Sfx::Count)), 1.5f, (i % 5 - 2) * 0.5f);

        audio.setMusic(1.0f, true);
        int loudest = 0;

        for (int block = 0; block < 40; ++block) {
            audio.render(out.data(), 2048);

            for (int16_t v : out)
                loudest = std::max(loudest, std::abs(static_cast<int>(v)));
        }

        CHECK(audio.activeVoices() <= 20);
        CHECK(loudest > 5000 && loudest < 32000);

        // La musica suena sola y cambia con la intensidad.
        Audio m1, m2;
        CHECK(m1.init(22050) && m2.init(22050));
        m1.setMusic(0.1f, true);
        m2.setMusic(1.0f, true);
        double e1 = 0, e2 = 0;

        for (int block = 0; block < 120; ++block) {
            m1.render(out.data(), 2048);
            for (int16_t v : out) e1 += static_cast<double>(v) * v;
            m2.render(out.data(), 2048);
            for (int16_t v : out) e2 += static_cast<double>(v) * v;
        }

        std::printf("energia musica: baja=%.3g alta=%.3g\n", e1, e2);
        CHECK(e1 > 1e9);
        CHECK(e2 > e1 * 1.5);

        // Sin musica y sin sonidos: silencio exacto.
        Audio quiet;
        quiet.init(22050);
        quiet.render(out.data(), 2048);
        long long total = 0;
        for (int16_t v : out) total += std::abs(static_cast<int>(v));
        CHECK(total == 0);

        // Integrado: el juego completo emite sonidos al jugar.
        Engine sonic;
        EngineConfig sc;
        sc.sampleRate = 22050;
        sc.tutorial = false;
        CHECK(sonic.init(files, sc, error));
        InputState act;
        act.fire = true;
        act.moveY = 1;
        int voicesSeen = 0;

        for (int i = 0; i < 60 * 6; ++i) {
            act.jump = (i % 50) == 0;
            sonic.update(act, 1.0f / 60.0f);
            sonic.audio.render(out.data(), 800);
            voicesSeen = std::max(voicesSeen, sonic.audio.activeVoices());
        }

        std::printf("voces simultaneas vistas en juego: %d\n", voicesSeen);
        CHECK(voicesSeen >= 2);
    }

    // Omitir el tutorial desde el principio lleva a las oleadas.
    {
        Engine quick;
        EngineConfig c;
        c.tutorial = false;
        CHECK(quick.init(files, c, error));
        CHECK(!quick.game().tutorialActive());
    }
    {
        Engine quick;
        EngineConfig c;
        CHECK(quick.init(files, c, error));
        CHECK(quick.game().tutorialActive());
        InputState skip;
        skip.skip = true;
        quick.update(skip, 0.016f);
        CHECK(!quick.game().tutorialActive());
    }

    // Simulacion: el jugador no atraviesa el suelo ni las paredes.
    InputState in;
    in.moveY = 1;
    for (int i = 0; i < 600; ++i) {
        in.dash = (i % 40) == 0;
        in.jump = (i % 55) == 0;
        in.fire = true;
        in.turn = (i % 200 < 20) ? 0.1f : 0.0f;
        engine.update(in, 1.0f / 60.0f);
        const Vector3& pos = engine.game().position();
        CHECK(pos.y > -0.1f);
        CHECK(std::fabs(pos.x) < 20.1f && std::fabs(pos.z) < 20.1f);
        if (failures)
            break;
        if (i % 60 == 0)
            engine.render();
    }

    // ---------------- Detalle y modo grafico ----------------
    {
        auto makeEngine = [&](Engine& e, EngineConfig c) {
            c.cols = 80;
            c.rows = 40;
            c.tutorial = false;
            std::string err;
            CHECK(e.init(files, c, err));
        };

        // Mas detalle = mas celdas (el nivel 2 es la cuadricula base).
        {
            Engine e;
            EngineConfig c;
            c.samples = 2;
            makeEngine(e, c);
            CHECK(e.detail() == 2);
            CHECK(e.mode() == RenderMode::Characters);
            CHECK(e.detailCount() == Engine::DETAIL_LEVELS);
            CHECK(e.cells().cols == 80 && e.cells().rows == 40);

            int last = 0;
            for (int level = 0; level < e.detailCount(); ++level) {
                e.setDetail(level);
                CHECK(e.detail() == level);
                CHECK(e.cells().cols > last);
                last = e.cells().cols;
                const CellBuffer& cb = e.render();
                int visible = 0;
                for (const Cell& cell : cb.cells) visible += cell.glyph != 0;
                CHECK(visible > cb.cols * cb.rows / 10);
                CHECK(e.image().width % (cb.cols * 2) == 0);
            }

            // Subir demasiado se queda en el ultimo nivel.
            e.setDetail(99);
            CHECK(e.detail() == e.detailCount() - 1);
            e.setDetail(-5);
            CHECK(e.detail() == 0);
            CHECK(e.settingsChanged());
            CHECK(!e.settingsChanged());

            // El aviso aparece en pantalla.
            e.setDetail(3);
            const CellBuffer& cb = e.render();
            int onRow = 0;
            for (int x = 0; x < cb.cols; ++x)
                onRow += cb.cells[(cb.rows - 4) * cb.cols + x].glyph != 0;
            CHECK(onRow > 8);

            // Cambiar el tamano conserva el detalle elegido.
            e.setDetail(4);
            e.resize(100, 50, 16.0f / 9.0f);
            CHECK(e.detail() == 4);
            CHECK(e.cells().cols > 100);
        }

        // Limites de la Wii: pocas celdas y pocos pixeles, nunca se pasan.
        {
            Engine e;
            EngineConfig c;
            c.samples = 1;
            c.maxCells = 9600;
            c.maxPixels = 70000;
            c.graphicsScale = 3.0f;
            makeEngine(e, c);
            c.cols = 96;
            e.resize(96, 40, 16.0f / 9.0f);

            for (RenderMode m : {RenderMode::Characters, RenderMode::Graphics}) {
                e.setMode(m);
                CHECK(e.detailCount() >= 3);

                for (int level = 0; level < e.detailCount(); ++level) {
                    e.setDetail(level);
                    CHECK(e.cells().cols * e.cells().rows <= 9600);
                    CHECK(e.image().width * e.image().height <= 70000 + 2000);
                    e.render();
                }
            }

            std::printf("limites tipo Wii: caracteres/graficos siguen dentro del presupuesto\n");
        }

        // Cuadricula fija (terminal): las celdas no cambian, el detalle afina el muestreo.
        {
            Engine e;
            EngineConfig c;
            c.scalableGrid = false;
            makeEngine(e, c);
            e.setDetail(0);
            const int w0 = e.image().width;
            e.setDetail(5);
            CHECK(e.cells().cols == 80 && e.cells().rows == 40);
            CHECK(e.image().width > w0 * 2);
        }

        // Modo grafico: imagen en pixeles y celdas transparentes solo con el HUD.
        {
            Engine e;
            EngineConfig c;
            c.samples = 2;
            c.mode = RenderMode::Graphics;
            makeEngine(e, c);
            CHECK(e.graphics());
            CHECK(e.image().width >= 300 && e.image().height >= 200);

            // Aspecto de la imagen igual al de la cuadricula (celda de 8x12).
            const float shape = static_cast<float>(e.image().width) / e.image().height;
            const float grid = (80.0f * 8) / (40.0f * 12);
            CHECK(std::fabs(shape - grid) < 0.06f);

            InputState idle;
            for (int i = 0; i < 30; ++i)
                e.update(idle, 1.0f / 60.0f);

            const CellBuffer& cb = e.render();
            int clear = 0, glyphs = 0;
            for (const Cell& cell : cb.cells) {
                clear += cell.bgAlpha == 0;
                glyphs += cell.glyph != 0;
            }

            CHECK(clear > cb.cols * cb.rows / 2);   // casi todo deja ver la imagen
            CHECK(glyphs > 5);                       // pero el HUD sigue ahi

            // La imagen tiene color y variedad (cielo, suelo, paredes), no un bloque liso.
            const Framebuffer& img = e.image();
            long long sum = 0, sumSq = 0;
            for (const Pixel& p : img.pixels) {
                int v = p.r + p.g + p.b;
                sum += v;
                sumSq += static_cast<long long>(v) * v;
            }
            const double n = static_cast<double>(img.pixels.size());
            const double variance = sumSq / n - (sum / n) * (sum / n);
            CHECK(variance > 400.0);

            // Captura: imagen + HUD (el tamano sale de la cuadricula base).
            int w = 0, h = 0;
            std::vector<uint8_t> rgb = e.toRGB(w, h);
            CHECK(w == 80 * 8 && h == 40 * 12);
            CHECK(rgb.size() == static_cast<size_t>(w) * h * 3);

            // Volver a caracteres: celdas opacas otra vez.
            e.setMode(RenderMode::Characters);
            const CellBuffer& back = e.render();
            int opaque = 0;
            for (const Cell& cell : back.cells) opaque += cell.bgAlpha == 255;
            CHECK(opaque == back.cols * back.rows);
            CHECK(!back.overlay);
        }

        // Los ajustes se guardan y se recuperan (y un archivo ausente no rompe nada).
        {
            const std::string path = "ascii_settings_test.cfg";
            Engine a, b;
            EngineConfig c;
            c.samples = 2;
            makeEngine(a, c);
            makeEngine(b, c);
            CHECK(!loadSettings("no_existe_este_archivo.cfg", b));

            a.setMode(RenderMode::Graphics);
            a.setDetail(3);
            CHECK(saveSettings(path, a));
            CHECK(loadSettings(path, b));
            CHECK(b.graphics());
            CHECK(b.detail() == 3);
            CHECK(!b.settingsChanged());   // lo cargado no cuenta como cambio

            // Un valor fuera de rango se recorta, no rompe.
            std::FILE* f = std::fopen(path.c_str(), "wb");
            std::fputs("detail=99\nmode=characters\n", f);
            std::fclose(f);
            CHECK(loadSettings(path, b));
            CHECK(!b.graphics());
            CHECK(b.detail() == b.detailCount() - 1);
            std::remove(path.c_str());
        }

    }

    // Tamanos extremos.
    engine.resize(1, 1, 0);
    engine.render();
    engine.resize(1000, 1000, 2.0f);
    engine.render();
    engine.setMode(RenderMode::Graphics);
    engine.setDetail(5);
    engine.render();
    engine.resize(1, 1, 0);
    engine.render();
    engine.resize(1000, 1000, 2.0f);
    engine.render();

    std::printf("%s (%d fallos), bajas %d\n", failures ? "ERROR" : "OK", failures,
                engine.game().kills());
    return failures ? 1 : 0;
}
