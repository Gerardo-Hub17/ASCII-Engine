#include "GlyphRenderer.hpp"

#include <algorithm>
#include <cmath>

namespace ASCIIEngine {

namespace {

// Devuelve el caracter de borde segun hacia donde queda lo cercano.
char edgeCharacter(int gx, int gy) {
    int ax = std::abs(gx), ay = std::abs(gy);

    if (ax > ay * 2) return '|';
    if (ay > ax * 2) return gy > 0 ? '_' : '-';
    return (gx > 0) == (gy > 0) ? '/' : '\\';
}

inline uint8_t clampByte(float v) {
    return static_cast<uint8_t>(v < 0 ? 0 : (v > 255 ? 255 : v));
}

}

void GlyphRenderer::convert(const Framebuffer& fb, const FontLibrary& fonts,
                            CellBuffer& out) const {
    if (out.cols <= 0 || out.rows <= 0 || fonts.count() == 0)
        return;

    const int cw = fb.width / out.cols;
    const int ch = fb.height / out.rows;
    const int rw = std::max(1, cw / 2);
    const int rh = std::max(1, ch / 3);

    for (int cy = 0; cy < out.rows; ++cy) {
        for (int cx = 0; cx < out.cols; ++cx) {
            const int x0 = cx * cw;
            const int y0 = cy * ch;

            float region[SHAPE_REGIONS] = {};
            float sr = 0, sg = 0, sb = 0, weight = 0;
            float minIz = 1e30f, maxIz = 0;
            int votes[32] = {};
            int nearIndex = y0 * fb.width + x0;

            for (int y = 0; y < ch; ++y) {
                for (int x = 0; x < cw; ++x) {
                    int idx = (y0 + y) * fb.width + x0 + x;
                    const Pixel& p = fb.pixels[idx];

                    float luma = 0.299f * p.r + 0.587f * p.g + 0.114f * p.b;
                    float peak = static_cast<float>(std::max({p.r, p.g, p.b}));
                    // Mezcla con el canal maximo para que rojos y azules no se apaguen.
                    float light = (luma + peak) * (0.5f / 255.0f);

                    int r = std::min(2, y / rh) * 2 + std::min(1, x / rw);
                    region[r] += light;

                    float w = light + 0.02f;
                    sr += p.r * w;
                    sg += p.g * w;
                    sb += p.b * w;
                    weight += w;

                    float iz = fb.invDepth[idx];
                    minIz = std::min(minIz, iz);
                    if (iz > maxIz) {
                        maxIz = iz;
                        nearIndex = idx;
                    }

                    ++votes[fb.tags[idx] & 31];
                }
            }

            int fontId = 0;
            for (int i = 1; i < 32; ++i)
                if (votes[i] > votes[fontId])
                    fontId = i;

            if (fontId >= fonts.count())
                fontId = 0;

            Cell& cell = out.cells[cy * out.cols + cx];

            sr /= weight;
            sg /= weight;
            sb /= weight;

            float peak = std::max({sr, sg, sb, 1.0f});
            float level = std::sqrt(peak / 255.0f);
            float boost = (30.0f + 225.0f * std::min(1.0f, level * 1.1f)) / peak;
            float mid = (sr + sg + sb) / 3.0f;

            cell.fg = {clampByte((mid + (sr - mid) * 1.2f) * boost),
                       clampByte((mid + (sg - mid) * 1.2f) * boost),
                       clampByte((mid + (sb - mid) * 1.2f) * boost)};
            cell.bg = {clampByte(sr * background),
                       clampByte(sg * background),
                       clampByte(sb * background)};

            // Contorno: dentro de la celda hay un salto grande de profundidad.
            if (outlines && (fb.tags[nearIndex] & TAG_OUTLINE) && maxIz > 0 &&
                minIz < maxIz * 0.75f) {
                float limit = maxIz * 0.82f;
                int gx = 0, gy = 0, inside = 0;

                for (int y = 0; y < ch; ++y) {
                    for (int x = 0; x < cw; ++x) {
                        if (fb.invDepth[(y0 + y) * fb.width + x0 + x] < limit)
                            continue;

                        ++inside;
                        gx += (x * 2 + 1 > cw) ? 1 : ((x * 2 + 1 < cw) ? -1 : 0);
                        gy += (y * 2 + 1 > ch) ? 1 : ((y * 2 + 1 < ch) ? -1 : 0);
                    }
                }

                if (inside > 0 && inside < cw * ch && (gx != 0 || gy != 0)) {
                    const Pixel& n = fb.pixels[nearIndex];
                    float np = std::max<float>(1.0f, std::max({n.r, n.g, n.b}));
                    float k = std::min(255.0f, np * 1.8f + 40.0f) / np;

                    cell.glyph = fonts.textGlyph(0, edgeCharacter(gx, gy));
                    cell.fg = {clampByte(n.r * k), clampByte(n.g * k), clampByte(n.b * k)};
                    continue;
                }
            }

            const float inv = static_cast<float>(SHAPE_REGIONS) / (cw * ch);
            int key = 0;

            for (int r = SHAPE_REGIONS - 1; r >= 0; --r) {
                float t = std::min(1.0f, region[r] * inv * exposure);
                int q = static_cast<int>(t * 3.0f + 0.5f);
                key = (key << 2) | q;
            }

            const Font& font = fonts.font(fontId);
            uint16_t local = font.lut[key];
            const Glyph& g = font.glyphs[local];

            bool empty = true;
            for (float s : g.shape)
                if (s > 0) {
                    empty = false;
                    break;
                }

            cell.glyph = empty ? 0 : static_cast<uint16_t>(font.base + local);
        }
    }
}

}
