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
            case GoalKind::Punch:
            case GoalKind::Grab:
            case GoalKind::Throw:
            case GoalKind::Pickup: {
                if (k == 1 && st.goal != GoalKind::Throw)
                    game.debugPlace({0, 0, 12}, 0, 0);

                std::vector<Vector3> list = game.enemyPositions();
                maxEnemies = std::max(maxEnemies, static_cast<int>(list.size()));
                const Vector3 me = game.position();
                Vector3 target;
                bool haveTarget = false;
                float dist = 99.0f;

                if (!list.empty() && !game.holding()) {
                    size_t best = 0;

                    for (size_t i = 1; i < list.size(); ++i)
                        if ((list[i] - me).length() < (list[best] - me).length())
                            best = i;

                    target = list[best] + Vector3(0, 0.9f, 0);
                    haveTarget = true;
                } else if (list.empty() && st.goal == GoalKind::Pickup) {
                    // Sin enemigos: va a por el paquete de balas del suelo.
                    std::vector<Vector3> packs = game.pickupPositions();

                    if (!packs.empty()) {
                        target = packs[0] + Vector3(0, 0.9f, 0);
                        haveTarget = true;
                    }
                }

                if (haveTarget) {
                    Vector3 d = target - (me + Vector3(0, 1.55f, 0));
                    float flat = std::sqrt(d.x * d.x + d.z * d.z);
                    dist = flat;
                    game.debugPlace(me, std::atan2(-d.x, -d.z), std::atan2(d.y, flat));
                    bot.moveY = flat > 1.8f ? 1.0f : 0.0f;
                }

                if (st.goal == GoalKind::Punch || st.goal == GoalKind::Pickup)
                    bot.fire = haveTarget && dist < 2.8f && !game.holding() && (k % 20) < 2;
                else if (st.goal == GoalKind::Grab)
                    bot.reload = haveTarget && dist < 2.4f && !game.holding() && (k % 16) == 1;
                else if (st.goal == GoalKind::Throw)
                    bot.reload = game.holding() && (k % 30) == 3;

                break;
            }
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
        CHECK(game.stats().punchHits >= 4 && game.stats().grabs >= 1 && game.stats().throws >= 1);
        CHECK(game.stats().pickups >= 1);

        // Pasados unos segundos el motor carga la campaña (La Plaza) con las balas del jugador.
        InputState idle;
        for (int i = 0; i < 60 * 5; ++i)
            engine.update(idle, dt);
        CHECK(game.levelTitle() == "La Plaza");
        CHECK(!game.tutorialActive());
        CHECK(game.enemiesAlive() == 0);
        CHECK(game.reserve(0) >= 24);
        engine.render();

        // Vuelve a la arena (sin tutorial) para las pruebas que siguen.
        CHECK(engine.changeLevel("maps/arena.aemap", false));
        CHECK(!engine.changeLevel("maps/no_existe.aemap"));
        CHECK(engine.game().levelTitle().empty());
    }

    // Sin tutorial, la arena sigue siendo el modo de oleadas infinitas.
    {
        Engine waves;
        EngineConfig wc;
        wc.map = "maps/arena.aemap";
        wc.tutorial = false;
        CHECK(waves.init(files, wc, error));
        InputState idle;
        for (int i = 0; i < 60 * 3; ++i)
            waves.update(idle, 1.0f / 60.0f);
        CHECK(waves.game().wave() >= 1 && waves.game().enemiesAlive() > 0);
        CHECK(waves.game().levelTitle().empty());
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

    // ---------------- Municion, puños, agarre y muñecos ----------------
    {
        // Partida sin tutorial con un centinela lejano (evita que lleguen oleadas nuevas).
        auto fresh = [&](Engine& e2) -> Game& {
            EngineConfig c2;
            c2.tutorial = false;
            CHECK(e2.init(files, c2, error));
            Game& g2 = e2.game();
            g2.debugClearEnemies();
            g2.debugSpawn("brute", {-18, 0, -18}, false);
            g2.debugPlace({0, 0, 15}, 0, 0);
            return g2;
        };
        auto run = [&](Engine& e2, const InputState& in2, float seconds) {
            for (int i = 0; i < static_cast<int>(seconds * 60); ++i)
                e2.update(in2, 1.0f / 60.0f);
        };

        const InputState none;
        InputState fireIn, reloadIn, swapIn;
        fireIn.fire = true;
        reloadIn.reload = true;
        swapIn.swap = true;

        // Hay tres armas: revolver, escopeta y puños.
        {
            Engine e2;
            Game& g2 = fresh(e2);
            Level lv;
            FontLibrary f2;
            CHECK(lv.load(files, f2, "maps/arena.aemap", error));
            CHECK(lv.weapons.size() == 3 && lv.weapons[2].fists && lv.weapons[0].pickupMesh >= 0);
            CHECK(lv.findEnemyType("dummy") >= 0 && lv.enemyTypes[lv.findEnemyType("dummy")].hopper);
            CHECK(g2.reserve(0) == lv.weapons[0].reserveStart && g2.reserve(0) > 0);
        }

        // Recarga con reserva: solo se carga lo que hay.
        {
            Engine e2;
            Game& g2 = fresh(e2);
            g2.debugSetAmmo(0, 2, 3);
            run(e2, reloadIn, 0.05f);
            run(e2, none, 2.2f);
            CHECK(g2.ammo() == 5);
            CHECK(g2.reserve(0) == 0);

            // Sin reserva no se puede recargar.
            g2.debugSetAmmo(0, 1, 0);
            run(e2, reloadIn, 0.05f);
            CHECK(!g2.reloading());
            CHECK(g2.ammo() == 1);

            // Disparar con el cargador vacio recarga solo, si hay reserva.
            g2.debugSetAmmo(0, 0, 10);
            run(e2, fireIn, 0.1f);
            run(e2, none, 2.2f);
            CHECK(g2.ammo() == 6 && g2.reserve(0) == 4);
        }

        // Sin una sola bala se pasa solo a los puños.
        {
            Engine e2;
            Game& g2 = fresh(e2);
            g2.debugSetAmmo(0, 0, 0);
            run(e2, fireIn, 0.1f);
            run(e2, none, 1.0f);
            CHECK(g2.weaponIndex() == 2);
            CHECK(g2.stats().shots == 0);
        }

        // Los enemigos sueltan balas cuando te quedas sin ellas, y se recogen al acercarse.
        {
            Engine e2;
            Game& g2 = fresh(e2);

            for (int w = 0; w < 3; ++w)
                g2.debugSetAmmo(w, 0, 0);

            run(e2, swapIn, 0.05f);
            run(e2, none, 0.9f);
            run(e2, swapIn, 0.05f);
            run(e2, none, 0.9f);
            CHECK(g2.weaponIndex() == 2);

            const int d = g2.debugSpawn("dummy", {0, 0, 12.6f}, false);
            CHECK(d >= 0);
            int punches = 0;

            for (int i = 0; i < 60 * 6 && g2.debugEnemyHealth(d) > 0; ++i) {
                InputState in2;
                in2.fire = (i % 24) < 2;
                e2.update(in2, 1.0f / 60.0f);
            }

            punches = g2.stats().punchHits;
            std::printf("puños: %d golpes para matar a un muñeco, drops en el suelo %zu\n", punches,
                        g2.pickupsOnGround());
            CHECK(g2.stats().kills == 1);
            CHECK(punches >= 3 && punches <= 5);
            CHECK(g2.pickupsOnGround() >= 1);

            // Quieto: el paquete vuela hacia ti si estas cerca.
            run(e2, none, 1.5f);
            CHECK(g2.stats().pickups >= 1);
            CHECK(g2.reserve(0) + g2.reserve(1) > 0);
            CHECK(g2.pickupsOnGround() == 0);

            // Con la reserva llena el paquete se queda en el suelo.
            g2.debugSetAmmo(0, 6, 36);
            g2.debugDropAmmo(0, g2.position());
            const int before = g2.stats().pickups;
            run(e2, none, 1.0f);
            CHECK(g2.stats().pickups == before);
            CHECK(g2.reserve(0) == 36);
            CHECK(g2.pickupsOnGround() == 1);
        }

        // El deslizamiento se agota y no se puede mantener sin fin.
        {
            Engine e2;
            Game& g2 = fresh(e2);
            InputState sl;
            sl.moveY = 1;
            sl.slide = true;
            float slidingTime = 0, minEnergy = 1;

            for (int i = 0; i < 60 * 4; ++i) {
                e2.update(sl, 1.0f / 60.0f);
                slidingTime += g2.sliding() ? 1.0f / 60.0f : 0.0f;
                minEnergy = std::min(minEnergy, g2.slideEnergy());

                if (std::fabs(g2.position().z) > 18.0f)
                    g2.debugPlace({0, 0, 15}, 0, 0);
            }

            std::printf("deslizamiento: %.2f s de 4.0 s con el boton mantenido, energia minima %.2f\n",
                        slidingTime, minEnergy);
            CHECK(slidingTime > 0.8f && slidingTime < 1.5f);
            CHECK(minEnergy < 0.02f);

            // Al soltar se recupera.
            run(e2, none, 3.0f);
            CHECK(g2.slideEnergy() > 0.99f);
            sl.slide = true;
            run(e2, sl, 0.2f);
            CHECK(g2.sliding());
        }

        // Muñecos: saltan (se despegan del suelo, con reposo entre saltos), se acercan y dan cabezazos.
        {
            Engine e2;
            Game& g2 = fresh(e2);
            const int d = g2.debugSpawn("dummy", {0, 0, 4}, true);
            float startDistance = (g2.debugEnemyPosition(d) - g2.position()).length();
            int landings = 0, headbutts = 0, lastState = -1;
            bool wasAir = false, sawGround = false;
            float maxY = 0;
            float lowestHealth = 100;

            for (int i = 0; i < 60 * 8; ++i) {
                e2.update(none, 1.0f / 60.0f);
                const Vector3 p2 = g2.debugEnemyPosition(d);
                const bool air = p2.y > 0.12f;
                maxY = std::max(maxY, p2.y);
                landings += (wasAir && !air) ? 1 : 0;
                sawGround = sawGround || (!air && i > 30);
                wasAir = air;
                const int st = g2.debugEnemyState(d);
                headbutts += (st == 2 && lastState != 2) ? 1 : 0;
                lastState = st;
                lowestHealth = std::min(lowestHealth, g2.health());
                CHECK(p2.y < 2.5f);
            }

            const float endDistance = (g2.debugEnemyPosition(d) - g2.position()).length();
            std::printf("muñeco: salto max %.2f m, %d aterrizajes, %d cabezazos, distancia %.1f -> %.1f, vida del jugador %.0f\n",
                        maxY, landings, headbutts, startDistance, endDistance, lowestHealth);
            CHECK(maxY > 0.35f && maxY < 1.2f);
            CHECK(landings >= 3);
            CHECK(sawGround);
            CHECK(endDistance < startDistance);
            CHECK(headbutts >= 1);
            CHECK(lowestHealth < 100.0f);
        }

        // Un puño quita vida a corta distancia y no llega lejos.
        {
            Engine e2;
            Game& g2 = fresh(e2);
            run(e2, swapIn, 0.05f);
            run(e2, none, 0.9f);
            run(e2, swapIn, 0.05f);
            run(e2, none, 0.9f);
            CHECK(g2.weaponIndex() == 2);

            const int far = g2.debugSpawn("dummy", {0, 0, 8}, false);
            run(e2, fireIn, 0.05f);
            run(e2, none, 0.5f);
            CHECK(g2.stats().punches == 1 && g2.stats().punchHits == 0);
            CHECK(g2.debugEnemyHealth(far) >= 4.0f);

            g2.debugClearEnemies();
            g2.debugSpawn("brute", {-18, 0, -18}, false);
            const int near = g2.debugSpawn("dummy", {0, 0, 12.6f}, false);
            run(e2, none, 0.2f);
            run(e2, fireIn, 0.05f);
            run(e2, none, 0.4f);
            CHECK(g2.stats().punchHits == 1);
            CHECK(g2.debugEnemyHealth(near) < 4.0f && g2.debugEnemyHealth(near) > 2.0f);
        }

        // Agarrar, forcejear y lanzar contra una pared.
        {
            Engine e2;
            Game& g2 = fresh(e2);
            run(e2, swapIn, 0.05f);
            run(e2, none, 0.9f);
            run(e2, swapIn, 0.05f);
            run(e2, none, 0.9f);

            // De espaldas al muro sur (z = 20): el lanzamiento choca enseguida.
            g2.debugPlace({0, 0, 17.5f}, 3.14159265f, 0);
            const int d = g2.debugSpawn("dummy", {0, 0, 18.9f}, false);
            run(e2, none, 0.2f);
            run(e2, reloadIn, 0.05f);
            run(e2, none, 0.3f);
            CHECK(g2.holding());
            CHECK(g2.debugEnemyState(d) == 6);

            // Sujeto: queda delante, de cara, y no ataca.
            const float hp = g2.health();
            run(e2, none, 2.0f);
            CHECK(g2.holding());
            CHECK(g2.health() >= hp);
            const float flat = Vector3(g2.debugEnemyPosition(d).x - g2.position().x, 0,
                                       g2.debugEnemyPosition(d).z - g2.position().z).length();
            CHECK(flat > 0.6f && flat < 2.2f);

            // Golpeado estando agarrado hace mas dano que suelto.
            const float before = g2.debugEnemyHealth(d);
            run(e2, fireIn, 0.05f);
            run(e2, none, 0.4f);
            CHECK(before - g2.debugEnemyHealth(d) > 1.1f);

            const float thrownHp = g2.debugEnemyHealth(d);
            run(e2, reloadIn, 0.05f);
            run(e2, none, 0.05f);
            CHECK(!g2.holding());
            CHECK(g2.stats().throws == 1);
            run(e2, none, 0.6f);
            CHECK(g2.debugEnemyHealth(d) < thrownHp - 1.5f);      // se estrello contra el muro
            CHECK(g2.debugEnemyState(d) == 5);                    // y queda aturdido

            // Aturdido recibe el doble: golpe de gracia.
            const int kills = g2.stats().kills;
            g2.debugPlace({g2.debugEnemyPosition(d).x, 0, g2.debugEnemyPosition(d).z - 1.6f}, 3.14159265f, 0);
            run(e2, none, 0.1f);
            run(e2, fireIn, 0.05f);
            run(e2, none, 0.5f);
            CHECK(g2.stats().kills == kills + 1 || g2.debugEnemyHealth(d) < 0.5f);
        }

        // Lanzado contra otro enemigo: lo golpea.
        {
            Engine e2;
            Game& g2 = fresh(e2);
            run(e2, swapIn, 0.05f);
            run(e2, none, 0.9f);
            run(e2, swapIn, 0.05f);
            run(e2, none, 0.9f);
            g2.debugPlace({0, 0, 15}, 0, 0);
            const int a2 = g2.debugSpawn("dummy", {0, 0, 13.4f}, false);
            const int b2 = g2.debugSpawn("dummy", {0, 0, 9.5f}, false);
            run(e2, none, 0.2f);
            run(e2, reloadIn, 0.05f);
            run(e2, none, 0.3f);
            CHECK(g2.holding());
            run(e2, reloadIn, 0.05f);
            run(e2, none, 0.9f);
            const bool bHit = g2.debugEnemyHealth(b2) < 4.0f || g2.debugEnemyHealth(b2) < 0.0f;
            std::printf("lanzamiento contra otro: vida a=%.1f b=%.1f\n", g2.debugEnemyHealth(a2), g2.debugEnemyHealth(b2));
            CHECK(bHit);
        }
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


    // ------------------------------------------------------------ campaña (v0.7)
    {
        auto makeCampaign = [&](Engine& e, const std::string& map, bool tutorial) {
            EngineConfig c;
            c.map = map;
            c.tutorial = tutorial;
            c.samples = 1;
            std::string err;
            CHECK(e.init(files, c, err));
            if (!err.empty())
                std::printf("campana: %s\n", err.c_str());
        };
        InputState idle;
        auto run = [&](Engine& e, const InputState& in, int frames) {
            for (int i = 0; i < frames; ++i)
                e.update(in, 1.0f / 60.0f);
        };

        // El nivel carga: encuentros, rejas, puntos de control, salida y el jefe.
        Level plaza;
        {
            FontLibrary fonts;
            std::string err;
            CHECK(fonts.load(files, "terminal", err));
            CHECK(plaza.load(files, fonts, "maps/plaza.aemap", err));
            CHECK(plaza.campaign());
            CHECK(plaza.encounters.size() == 4);
            CHECK(plaza.gates.size() == 8);
            CHECK(plaza.checkpoints.size() >= 4);
            CHECK(plaza.hasExit);
            CHECK(plaza.clouds && plaza.sunDisc && !plaza.embers);
            CHECK(plaza.encounters.back().boss);
            CHECK(!plaza.ammoPacks.empty());
            int bosses = 0;
            for (const EnemyType& t : plaza.enemyTypes) bosses += t.boss;
            CHECK(bosses == 1);
            for (const Gate& g : plaza.gates) CHECK(g.triangles.size() >= 12);
        }

        // Cada zona de combate se puede cruzar: hay camino (grilla de navegacion) entre
        // el punto de control anterior y los enemigos que aparecen.
        {
            Engine e;
            makeCampaign(e, "maps/plaza.aemap", false);
            const Navigation& nav = e.game().navigation();
            CHECK(nav.freeCells() > 5000);

            for (const Encounter& en : plaza.encounters)
                for (const EncounterFoe& f : en.foes) {
                    if (!nav.walkable(f.position.x, f.position.z))
                        std::printf("foe bloqueado: %s en %.1f %.1f\n", en.name.c_str(), f.position.x, f.position.z);
                    CHECK(nav.walkable(f.position.x, f.position.z));
                }
        }

        // Estar en la calle inicial no dispara combates ni gasta navegacion.
        {
            Engine e;
            makeCampaign(e, "maps/plaza.aemap", false);
            run(e, idle, 120);
            CHECK(e.game().activeEncounter() < 0);
            CHECK(e.game().enemiesAlive() == 0);
            CHECK(e.game().encounterCount() == 4);
            CHECK(!e.game().gateClosed(0));      // g_plaza_in sigue abierta
            CHECK(e.game().gateClosed(1));       // g_plaza_out cerrada desde el inicio
            CHECK(e.game().pickupsOnGround() >= 2);   // paquetes fijos del mapa
        }

        // Entrar en la plaza activa el combate: se cierra la reja de atras y salen las oleadas.
        {
            Engine e;
            makeCampaign(e, "maps/plaza.aemap", false);
            Game& g = e.game();
            run(e, idle, 10);
            g.debugPlace({0, 0, -20}, 0, 0);
            run(e, idle, 5);
            CHECK(g.activeEncounter() == 0);
            CHECK(g.gateClosed(0) && g.gateClosed(1));
            CHECK(g.enemiesAlive() == 3);
            CHECK(g.debugEnemyEncounter(0) == 0);

            // La reja cerrada es solida: no se puede volver a la calle.
            g.debugPlace({0, 0, -15}, 0, 0);
            InputState back;
            back.moveY = -1;
            run(e, back, 90);
            CHECK(g.position().z < -13.5f);

            // Si el jugador muere, vuelve al punto de control con todo reiniciado.
            g.debugSetHealth(-1);
            run(e, idle, 10);
            InputState fire;
            fire.fire = true;
            run(e, fire, 120);
            run(e, idle, 2);
            CHECK(g.health() > 99.0f);
            CHECK(g.deaths() == 1);
            CHECK(g.activeEncounter() < 0);
            CHECK(g.enemiesAlive() == 0);
            CHECK(!g.gateClosed(0));
            CHECK(g.position().z > -10.0f);       // en la calle, no dentro del combate
        }

        // Matar a todos de una oleada trae la siguiente; al final se abre la salida.
        {
            Engine e;
            makeCampaign(e, "maps/plaza.aemap", false);
            Game& g = e.game();
            g.debugPlace({0, 0, -20}, 0, 0);
            run(e, idle, 5);
            CHECK(g.activeEncounter() == 0);

            auto killAll = [&]() {
                for (int i = 0; i < g.debugEnemyCount(); ++i)
                    g.debugHurtEnemy(i, 1000.0f);
                run(e, idle, 10);
            };

            killAll();
            run(e, idle, 150);                    // la pausa entre oleadas
            CHECK(g.enemiesAlive() == 3);         // oleada 2: toro + 2 novillos
            CHECK(g.activeEncounter() == 0);
            killAll();
            run(e, idle, 20);
            CHECK(g.activeEncounter() < 0);
            CHECK(g.encountersDone() == 1);
            CHECK(!g.gateClosed(0) && !g.gateClosed(1));     // todo abierto
            CHECK(g.pickupsOnGround() >= 1);
        }

        // Punto de control: al pasar cerca se activa y se vuelve alli.
        {
            Engine e;
            makeCampaign(e, "maps/plaza.aemap", false);
            Game& g = e.game();
            CHECK(g.checkpointIndex() == -1);
            g.debugPlace({0, 0, -8}, 0, 0);
            run(e, idle, 5);
            CHECK(g.checkpointIndex() == 0);
        }

        // El jefe: onda de choque que se esquiva saltando, furia al 50% con refuerzos.
        {
            Engine e;
            makeCampaign(e, "maps/plaza.aemap", false);
            Game& g = e.game();
            g.debugPlace({0, 0, -160}, 0, 0);
            run(e, idle, 5);
            CHECK(g.activeEncounter() == 3);
            CHECK(g.bossAlive());
            CHECK(g.bossHealth() > 0.99f);
            CHECK(g.enemiesAlive() == 1);

            // Se queda lejos y observamos hasta que use el pisoton.
            bool slammed = false;
            float hpBefore = 100.0f;
            for (int i = 0; i < 60 * 40 && !slammed; ++i) {
                g.debugSetHealth(100.0f);
                e.update(idle, 1.0f / 60.0f);
                slammed = g.debugWaveCount() > 0;
                hpBefore = g.health();
            }
            CHECK(slammed);
            (void)hpBefore;

            // Con la onda en marcha, un salto la deja pasar por debajo; en el suelo duele.
            const Vector3 boss = g.debugEnemyPosition(0);
            CHECK(g.debugWaveRadius() > 0.5f);
            g.debugSetHealth(100.0f);
            bool hitInAir = false;
            for (int i = 0; i < 8 && g.debugWaveCount() > 0; ++i) {
                g.debugPlace({boss.x, 1.4f, boss.z + g.debugWaveRadius()}, 0, 0);
                g.debugVelocity({0, 0, 0});
                e.update(idle, 1.0f / 600.0f);
                hitInAir = hitInAir || g.health() < 100.0f;
            }
            CHECK(!hitInAir);

            bool hitOnGround = false;
            for (int i = 0; i < 12 && g.debugWaveCount() > 0 && !hitOnGround; ++i) {
                g.debugPlace({boss.x, 0.0f, boss.z + g.debugWaveRadius()}, 0, 0);
                g.debugVelocity({0, 0, 0});
                e.update(idle, 1.0f / 600.0f);
                hitOnGround = g.health() < 100.0f;
            }
            CHECK(hitOnGround);
        }

        {
            Engine e;
            makeCampaign(e, "maps/plaza.aemap", false);
            Game& g = e.game();
            g.debugPlace({0, 0, -160}, 0, 0);
            run(e, idle, 5);
            CHECK(g.bossAlive());

            // Pegada de la onda de choque contra el suelo: quita vida si estas en el suelo.
            // Fase 2: al bajar de la mitad, ruge e invoca novillos.
            g.debugHurtEnemy(0, 36.0f);        // 70 -> 34 (< 50%)
            int summoned = 0;
            for (int i = 0; i < 60 * 12; ++i) {
                g.debugSetHealth(100.0f);
                e.update(idle, 1.0f / 60.0f);
                summoned = std::max(summoned, static_cast<int>(g.enemiesAlive()));
                if (summoned >= 4)
                    break;
            }
            CHECK(summoned >= 4);              // jefe + 3 novillos invocados
            CHECK(g.bossHealth() < 0.5f);

            // Matarlo termina el combate, abre la salida y suena fanfarria.
            for (int i = 0; i < g.debugEnemyCount(); ++i)
                g.debugHurtEnemy(i, 1000.0f);
            for (int i = 0; i < 60 * 6; ++i) {
                g.debugSetHealth(100.0f);
                e.update(idle, 1.0f / 60.0f);
            }
            CHECK(!g.bossAlive());
            CHECK(g.activeEncounter() < 0);
            CHECK(g.encountersDone() >= 1);
            CHECK(!g.gateClosed(6) && !g.gateClosed(7));

            // La salida solo cuenta con todos los combates hechos.
            g.debugPlace({0, 0, -212}, 0, 0);
            run(e, idle, 5);
            CHECK(!g.levelComplete());
        }

        // Cambio de nivel: terminar el tutorial lleva a la campaña con las balas del jugador.
        {
            Engine e;
            makeCampaign(e, "maps/arena.aemap", true);
            Game& g = e.game();
            CHECK(g.tutorialActive());
            g.skipTutorial();
            g.debugSetAmmo(0, 3, 30);
            run(e, idle, 60 * 5);
            CHECK(g.levelTitle() == "La Plaza");
            CHECK(!g.tutorialActive());
            CHECK(g.ammo() == 3);
            CHECK(g.reserve(0) == 30);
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
