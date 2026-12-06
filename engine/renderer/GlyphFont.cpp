#include "GlyphFont.hpp"

#include <algorithm>
#include <cstdlib>

#include "../assets/Text.hpp"

namespace ASCIIEngine {

namespace {

int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

void computeShape(Glyph& g) {
    for (int r = 0; r < SHAPE_REGIONS; ++r) {
        int ox = (r % 2) * (GLYPH_W / 2);
        int oy = (r / 2) * (GLYPH_H / 3);
        int sum = 0;

        for (int y = 0; y < GLYPH_H / 3; ++y)
            for (int x = 0; x < GLYPH_W / 2; ++x)
                sum += g.alpha[(oy + y) * GLYPH_W + ox + x];

        g.shape[r] = sum / (255.0f * (GLYPH_W / 2) * (GLYPH_H / 3));
    }
}

// Precalcula, para cada forma posible, el glifo que mas se le parece.
void buildLut(Font& f) {
    float peak = 0.001f;

    for (const Glyph& g : f.glyphs)
        for (float s : g.shape)
            peak = std::max(peak, s);

    std::vector<float> norm(f.glyphs.size() * (SHAPE_REGIONS + 1));

    for (size_t i = 0; i < f.glyphs.size(); ++i) {
        float* n = &norm[i * (SHAPE_REGIONS + 1)];
        float mean = 0;

        for (int r = 0; r < SHAPE_REGIONS; ++r) {
            n[r] = f.glyphs[i].shape[r] / peak;
            mean += n[r];
        }

        n[SHAPE_REGIONS] = mean / SHAPE_REGIONS;
    }

    f.lut.assign(SHAPE_KEYS, 0);

    for (int key = 0; key < SHAPE_KEYS; ++key) {
        float target[SHAPE_REGIONS];
        float mean = 0;
        int k = key;

        for (int r = 0; r < SHAPE_REGIONS; ++r, k >>= 2) {
            target[r] = (k & 3) / 3.0f;
            mean += target[r];
        }

        mean /= SHAPE_REGIONS;

        float best = 1e9f;

        for (size_t i = 0; i < f.glyphs.size(); ++i) {
            const float* n = &norm[i * (SHAPE_REGIONS + 1)];
            float dm = n[SHAPE_REGIONS] - mean;
            float d = dm * dm * 6.0f;

            for (int r = 0; r < SHAPE_REGIONS && d < best; ++r)
                d += (n[r] - target[r]) * (n[r] - target[r]);

            if (d < best) {
                best = d;
                f.lut[key] = static_cast<uint16_t>(i);
            }
        }
    }
}

}

bool FontLibrary::load(const FileSystem& fs, const std::string& name, std::string& error) {
    std::string text;

    if (!fs.read("fonts/" + name + ".aefont", text)) {
        error = "no se pudo leer fonts/" + name + ".aefont";
        return false;
    }

    return parse(text, name, error);
}

bool FontLibrary::parse(const std::string& text, const std::string& name, std::string& error) {
    LineReader reader(text);
    std::vector<std::string> w;

    if (!reader.next(w) || w[0] != "AEFONT" || w.size() < 4 || w[1] != "1" ||
        std::atoi(w[2].c_str()) != GLYPH_W || std::atoi(w[3].c_str()) != GLYPH_H) {
        error = name + ": cabecera invalida (se espera 'AEFONT 1 8 12')";
        return false;
    }

    Font font;
    font.name = name;
    font.base = static_cast<uint16_t>(all_.size());

    while (reader.next(w)) {
        if (w[0] != "g")
            continue;

        if (w.size() < 3 || w[2].size() != GLYPH_W * GLYPH_H) {
            error = name + ": glifo mal formado en la linea " + std::to_string(reader.line());
            return false;
        }

        Glyph g;
        g.codepoint = static_cast<uint32_t>(std::strtoul(w[1].c_str(), nullptr, 16));

        for (int i = 0; i < GLYPH_W * GLYPH_H; ++i) {
            int v = hexValue(w[2][i]);

            if (v < 0) {
                error = name + ": pixel invalido en la linea " + std::to_string(reader.line());
                return false;
            }

            g.alpha[i] = static_cast<uint8_t>(v * 17);
        }

        computeShape(g);
        font.glyphs.push_back(g);
    }

    if (font.glyphs.empty() || all_.size() + font.glyphs.size() > 2048 || fonts_.size() >= 32) {
        error = name + ": fuente vacia o demasiados glifos";
        return false;
    }

    buildLut(font);
    all_.insert(all_.end(), font.glyphs.begin(), font.glyphs.end());

    std::vector<int> map(128, -1);

    for (size_t i = 0; i < font.glyphs.size(); ++i)
        if (font.glyphs[i].codepoint < 128 && map[font.glyphs[i].codepoint] < 0)
            map[font.glyphs[i].codepoint] = font.base + static_cast<int>(i);

    text_.push_back(map);
    fonts_.push_back(std::move(font));
    return true;
}

int FontLibrary::find(const std::string& name) const {
    for (size_t i = 0; i < fonts_.size(); ++i)
        if (fonts_[i].name == name)
            return static_cast<int>(i);

    return -1;
}

uint16_t FontLibrary::textGlyph(int fontId, char c) const {
    if (fontId < 0 || fontId >= count() || c == ' ')
        return 0;

    unsigned char u = static_cast<unsigned char>(c);
    int g = u < 128 ? text_[fontId][u] : -1;

    if (g < 0 && fontId != 0 && u < 128)
        g = text_[0][u];

    if (g < 0)
        g = text_[0][static_cast<int>('?')];

    return g < 0 ? 0 : static_cast<uint16_t>(g);
}

int FontLibrary::atlasHeight() const {
    int rows = (glyphCount() + ATLAS_COLUMNS - 1) / ATLAS_COLUMNS;
    return ((rows * GLYPH_H + 7) / 8) * 8;
}

std::vector<uint8_t> FontLibrary::buildAtlas() const {
    std::vector<uint8_t> atlas(static_cast<size_t>(atlasWidth()) * atlasHeight(), 0);

    for (int i = 0; i < glyphCount(); ++i) {
        int ox = (i % ATLAS_COLUMNS) * GLYPH_W;
        int oy = (i / ATLAS_COLUMNS) * GLYPH_H;

        for (int y = 0; y < GLYPH_H; ++y)
            for (int x = 0; x < GLYPH_W; ++x)
                atlas[(oy + y) * atlasWidth() + ox + x] = all_[i].alpha[y * GLYPH_W + x];
    }

    return atlas;
}

}
