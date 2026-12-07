#pragma once

#include <string>
#include <vector>

#include "Framebuffer.hpp"
#include "GlyphFont.hpp"

namespace ASCIIEngine {

// Una celda en pantalla: que glifo, con que color y sobre que fondo.
struct Cell {
    uint16_t glyph = 0;
    Pixel fg;
    Pixel bg;
    uint8_t bgAlpha = 255;   // 255 = fondo opaco; menos deja ver la imagen de debajo (modo graficos)
};

// Resultado final de un cuadro. Los backends solo tienen que dibujar esto.
class CellBuffer {
public:
    int cols = 0;
    int rows = 0;
    std::vector<Cell> cells;
    bool overlay = false;     // capa transparente encima de una imagen (modo graficos)

    void resize(int c, int r) {
        cols = c;
        rows = r;
        cells.assign(static_cast<size_t>(c) * r, Cell{});
    }

    // Deja todas las celdas vacias y transparentes (para volver a dibujar el HUD).
    void clearOverlay() {
        Cell empty;
        empty.bgAlpha = 0;
        cells.assign(static_cast<size_t>(cols) * rows, empty);
    }

    Cell* at(int x, int y) {
        if (x < 0 || y < 0 || x >= cols || y >= rows)
            return nullptr;

        return &cells[y * cols + x];
    }

    void put(int x, int y, uint16_t glyph, Pixel fg);

    // Rellena un rectangulo con un fondo oscuro y sin caracteres.
    void fillRect(int x, int y, int w, int h, Pixel bg);
    void print(const FontLibrary& fonts, int font, int x, int y,
               const std::string& text, Pixel fg);

    // Letras gigantes construidas con caracteres.
    void printBig(const FontLibrary& fonts, int shapeFont, int x, int y,
                  const std::string& text, Pixel fg, uint16_t fill);

    // Dibuja las celdas a una imagen RGB (capturas y pruebas). Si hay `image`, las celdas
    // con fondo transparente dejan ver esa imagen (modo graficos).
    std::vector<uint8_t> toRGB(const FontLibrary& fonts, int& width, int& height,
                               const Framebuffer* image = nullptr) const;
};

}
