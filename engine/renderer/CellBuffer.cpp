#include "CellBuffer.hpp"

#include <algorithm>

#include "Utf8.hpp"

namespace ASCIIEngine {

void CellBuffer::put(int x, int y, uint16_t glyph, Pixel fg) {
    if (Cell* c = at(x, y)) {
        c->glyph = glyph;
        c->fg = fg;

        // Sobre una imagen no se toca el fondo: se ve el render debajo.
        if (overlay)
            return;

        c->bg = {static_cast<uint8_t>(c->bg.r / 2),
                 static_cast<uint8_t>(c->bg.g / 2),
                 static_cast<uint8_t>(c->bg.b / 2)};
    }
}

void CellBuffer::print(const FontLibrary& fonts, int font, int x, int y,
                       const std::string& text, Pixel fg) {
    std::vector<uint32_t> cps = utf8Decode(text);

    for (size_t i = 0; i < cps.size(); ++i) {
        put(x + static_cast<int>(i), y, fonts.textGlyphCp(font, cps[i]), fg);

        // Texto sobre una imagen: un fondo oscuro suave para que se lea.
        if (overlay)
            if (Cell* c = at(x + static_cast<int>(i), y))
                c->bgAlpha = std::max<uint8_t>(c->bgAlpha, 150);
    }
}

void CellBuffer::fillRect(int x, int y, int w, int h, Pixel bg) {
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i)
            if (Cell* c = at(x + i, y + j)) {
                c->glyph = 0;
                c->bg = bg;
                c->bgAlpha = overlay ? 215 : 255;
            }
}

void CellBuffer::printBig(const FontLibrary& fonts, int shapeFont, int x, int y,
                          const std::string& text, Pixel fg, uint16_t fill) {
    for (size_t i = 0; i < text.size(); ++i) {
        uint16_t index = fonts.textGlyph(shapeFont, text[i]);

        if (index == 0)
            continue;

        const Glyph& g = fonts.glyph(index);
        int ox = x + static_cast<int>(i) * (GLYPH_W - 1);

        // Un pixel del glifo = una columna; dos filas de pixeles = una celda.
        for (int py = 0; py < GLYPH_H; py += 2)
            for (int px = 0; px < GLYPH_W; ++px) {
                int a = g.alpha[py * GLYPH_W + px] + g.alpha[(py + 1) * GLYPH_W + px];

                if (a > 200)
                    put(ox + px, y + py / 2, fill, fg);
            }
    }
}

std::vector<uint8_t> CellBuffer::toRGB(const FontLibrary& fonts, int& width, int& height,
                                       const Framebuffer* image) const {
    width = cols * GLYPH_W;
    height = rows * GLYPH_H;
    std::vector<uint8_t> out(static_cast<size_t>(width) * height * 3);

    for (int cy = 0; cy < rows; ++cy) {
        for (int cx = 0; cx < cols; ++cx) {
            const Cell& c = cells[cy * cols + cx];
            const Glyph& g = fonts.glyph(c.glyph);

            for (int y = 0; y < GLYPH_H; ++y) {
                for (int x = 0; x < GLYPH_W; ++x) {
                    const int px = cx * GLYPH_W + x, py = cy * GLYPH_H + y;
                    int a = g.alpha[y * GLYPH_W + x];
                    Pixel base = c.bg;
                    int ba = 255;

                    if (image && image->width > 0) {
                        base = image->getPixel(px * image->width / width, py * image->height / height);
                        ba = 255 - c.bgAlpha;   // cuanto se ve de la imagen
                        // fondo = imagen * (1-alfa) + color del fondo * alfa
                        base = {static_cast<uint8_t>((base.r * ba + c.bg.r * (255 - ba)) / 255),
                                static_cast<uint8_t>((base.g * ba + c.bg.g * (255 - ba)) / 255),
                                static_cast<uint8_t>((base.b * ba + c.bg.b * (255 - ba)) / 255)};
                    }

                    uint8_t* p = &out[(static_cast<size_t>(py) * width + px) * 3];
                    p[0] = static_cast<uint8_t>((c.fg.r * a + base.r * (255 - a)) / 255);
                    p[1] = static_cast<uint8_t>((c.fg.g * a + base.g * (255 - a)) / 255);
                    p[2] = static_cast<uint8_t>((c.fg.b * a + base.b * (255 - a)) / 255);
                }
            }
        }
    }

    return out;
}

}
