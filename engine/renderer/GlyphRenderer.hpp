#pragma once

#include "CellBuffer.hpp"
#include "Framebuffer.hpp"
#include "GlyphFont.hpp"

namespace ASCIIEngine {

// Convierte el framebuffer en caracteres: elige el glifo por FORMA
// (no solo por brillo), la fuente segun el material y color por celda.
class GlyphRenderer {
public:
    float exposure = 1.15f;
    float background = 0.30f;   // cuanto color queda detras del caracter
    bool outlines = true;

    // El framebuffer debe medir (cols*2*k) x (rows*3*k).
    void convert(const Framebuffer& fb, const FontLibrary& fonts, CellBuffer& out) const;
};

}
