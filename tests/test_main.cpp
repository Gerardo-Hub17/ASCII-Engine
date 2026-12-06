// Pruebas sin dependencias. Uso: ascii_tests <carpeta assets>
#include <cmath>
#include <cstdio>
#include <string>

#include "Game.hpp"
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

    // Tamanos extremos.
    engine.resize(1, 1, 0);
    engine.render();
    engine.resize(1000, 1000, 2.0f);
    engine.render();

    std::printf("%s (%d fallos), bajas %d\n", failures ? "ERROR" : "OK", failures,
                engine.game().kills());
    return failures ? 1 : 0;
}
