#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "../assets/FileSystem.hpp"

namespace ASCIIEngine {

static constexpr int GLYPH_W = 8;
static constexpr int GLYPH_H = 12;
static constexpr int ATLAS_COLUMNS = 32;
static constexpr int SHAPE_REGIONS = 6;       // 2 columnas x 3 filas
static constexpr int SHAPE_KEYS = 4096;       // 4 niveles ^ 6 regiones

struct Glyph {
    uint32_t codepoint = ' ';                 // usado por la terminal
    uint8_t alpha[GLYPH_W * GLYPH_H] = {};
    float shape[SHAPE_REGIONS] = {};
};

struct Font {
    std::string name;
    uint16_t base = 0;                        // primer indice en el atlas
    std::vector<Glyph> glyphs;
    std::vector<uint16_t> lut;                // forma -> glifo (local)
};

class FontLibrary {
public:
    // Carga fonts/<nombre>.aefont. El primer glifo cargado debe ser el vacio.
    bool load(const FileSystem& fs, const std::string& name, std::string& error);
    bool parse(const std::string& text, const std::string& name, std::string& error);

    int find(const std::string& name) const;  // -1 si no existe
    const Font& font(int id) const { return fonts_[id]; }
    int count() const { return static_cast<int>(fonts_.size()); }
    int glyphCount() const { return static_cast<int>(all_.size()); }
    const Glyph& glyph(int atlasIndex) const { return all_[atlasIndex]; }

    // Indice de atlas para un caracter de texto (cae en '?' o vacio).
    uint16_t textGlyph(int fontId, char c) const;
    uint16_t textGlyphCp(int fontId, uint32_t codepoint) const;   // Latin-1

    // Busca cualquier codepoint (bordes, bloques...). 0 si la fuente no lo tiene.
    uint16_t glyphFor(int fontId, uint32_t codepoint) const;

    int atlasWidth() const { return ATLAS_COLUMNS * GLYPH_W; }
    int atlasHeight() const;                  // multiplo de 8
    std::vector<uint8_t> buildAtlas() const;  // 8 bits de alpha por pixel

private:
    std::vector<Font> fonts_;
    std::vector<Glyph> all_;
    std::vector<std::vector<int>> text_;      // por fuente: ASCII -> atlas
};

}
