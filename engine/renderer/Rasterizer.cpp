#include "Rasterizer.hpp"

#include <algorithm>
#include <cmath>

namespace ASCIIEngine {

namespace {

inline float fract(float v) {
    return v - std::floor(v);
}

float patternValue(Pattern p, float u, float v) {
    switch (p) {
    case Pattern::Grid:
        return (fract(u) < 0.07f || fract(v) < 0.07f) ? 2.1f : 0.8f;

    case Pattern::Brick: {
        float row = std::floor(v * 2.0f);
        float shift = (static_cast<int>(row) & 1) ? 0.5f : 0.0f;
        bool mortar = fract(v * 2.0f) < 0.14f || fract(u + shift) < 0.07f;
        return mortar ? 0.35f : 1.1f;
    }

    case Pattern::Noise: {
        int a = static_cast<int>(std::floor(u * 5.0f));
        int b = static_cast<int>(std::floor(v * 5.0f));
        uint32_t h = static_cast<uint32_t>(a) * 374761393u +
                     static_cast<uint32_t>(b) * 668265263u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return 0.65f + static_cast<float>((h >> 24) & 0xFF) / 400.0f;
    }

    case Pattern::Stripes:
        return fract((u + v) * 1.5f) < 0.5f ? 1.35f : 0.35f;

    case Pattern::None:
    default:
        return 1.0f;
    }
}

RasterVertex lerpVertex(const RasterVertex& a, const RasterVertex& b, float t) {
    RasterVertex r;
    r.view = a.view + (b.view - a.view) * t;
    r.world = a.world + (b.world - a.world) * t;
    r.color = a.color + (b.color - a.color) * t;
    return r;
}

struct Screen {
    float x, y, iz;
    Vector3 worldZ;  // world / z
    Vector3 colorZ;  // color / z
};

}

void Rasterizer::drawTriangle(Framebuffer& fb, const RasterVertex& a,
                              const RasterVertex& b, const RasterVertex& c,
                              const Surface& surface, int axis) const {
    const float nearZ = -projection.nearPlane;
    const RasterVertex* in[3] = {&a, &b, &c};

    int behind = 0;
    for (auto* v : in)
        if (v->view.z > nearZ) ++behind;

    if (behind == 3)
        return;

    if (behind == 0) {
        fill(fb, a, b, c, surface, axis);
        return;
    }

    // Recorte contra el plano cercano: 3 o 4 vertices de salida.
    RasterVertex out[4];
    int n = 0;

    for (int i = 0; i < 3; ++i) {
        const RasterVertex& p = *in[i];
        const RasterVertex& q = *in[(i + 1) % 3];
        bool pin = p.view.z <= nearZ;
        bool qin = q.view.z <= nearZ;

        if (pin && n < 4)
            out[n++] = p;

        if (pin != qin && n < 4)
            out[n++] = lerpVertex(p, q, (nearZ - p.view.z) / (q.view.z - p.view.z));
    }

    for (int i = 1; i + 1 < n; ++i)
        fill(fb, out[0], out[i], out[i + 1], surface, axis);
}

void Rasterizer::fill(Framebuffer& fb, const RasterVertex& a,
                      const RasterVertex& b, const RasterVertex& c,
                      const Surface& s, int axis) const {
    const RasterVertex* in[3] = {&a, &b, &c};
    Screen v[3];

    for (int i = 0; i < 3; ++i) {
        float iz = 1.0f / -in[i]->view.z;
        v[i].x = (in[i]->view.x * projection.fx * iz * 0.5f + 0.5f) * fb.width;
        v[i].y = (0.5f - in[i]->view.y * projection.fy * iz * 0.5f) * fb.height;
        v[i].iz = iz;
        v[i].worldZ = in[i]->world * iz;
        v[i].colorZ = in[i]->color * iz;
    }

    float area = (v[1].x - v[0].x) * (v[2].y - v[0].y) -
                 (v[2].x - v[0].x) * (v[1].y - v[0].y);

    // En pantalla (Y hacia abajo) las caras frontales tienen area negativa.
    if (area > -1e-6f) {
        if (!s.doubleSided || area < 1e-6f)
            return;
    }

    float invArea = 1.0f / area;

    float fminX = std::min({v[0].x, v[1].x, v[2].x});
    float fmaxX = std::max({v[0].x, v[1].x, v[2].x});
    float fminY = std::min({v[0].y, v[1].y, v[2].y});
    float fmaxY = std::max({v[0].y, v[1].y, v[2].y});

    if (fmaxX < 0 || fmaxY < 0 || fminX > fb.width || fminY > fb.height)
        return;

    int minX = static_cast<int>(std::max(0.0f, std::floor(fminX)));
    int maxX = static_cast<int>(std::min(float(fb.width - 1), std::ceil(fmaxX)));
    int minY = static_cast<int>(std::max(0.0f, std::floor(fminY)));
    int maxY = static_cast<int>(std::min(float(fb.height - 1), std::ceil(fmaxY)));

    // Coordenadas baricentricas incrementales.
    float d0x = (v[1].y - v[2].y) * invArea;
    float d0y = (v[2].x - v[1].x) * invArea;
    float d1x = (v[2].y - v[0].y) * invArea;
    float d1y = (v[0].x - v[2].x) * invArea;

    float px = minX + 0.5f;
    float py = minY + 0.5f;
    float row0 = ((v[2].x - v[1].x) * (py - v[1].y) -
                  (v[2].y - v[1].y) * (px - v[1].x)) * invArea;
    float row1 = ((v[0].x - v[2].x) * (py - v[2].y) -
                  (v[0].y - v[2].y) * (px - v[2].x)) * invArea;

    float fogRange = std::max(0.001f, fog.end - fog.start);
    float invScale = 1.0f / std::max(0.01f, s.patternScale);

    for (int y = minY; y <= maxY; ++y, row0 += d0y, row1 += d1y) {
        float w0 = row0;
        float w1 = row1;
        int idx = y * fb.width + minX;

        for (int x = minX; x <= maxX; ++x, ++idx, w0 += d0x, w1 += d1x) {
            float w2 = 1.0f - w0 - w1;

            if (w0 < -1e-5f || w1 < -1e-5f || w2 < -1e-5f)
                continue;

            float iz = w0 * v[0].iz + w1 * v[1].iz + w2 * v[2].iz;

            if (iz <= fb.invDepth[idx])
                continue;

            float z = 1.0f / iz;
            Vector3 color = (v[0].colorZ * w0 + v[1].colorZ * w1 + v[2].colorZ * w2) * z;

            if (s.pattern != Pattern::None) {
                Vector3 wp = (v[0].worldZ * w0 + v[1].worldZ * w1 + v[2].worldZ * w2) * z;
                float pu = axis == 0 ? wp.z : wp.x;
                float pv = axis == 1 ? wp.z : wp.y;
                color = color * patternValue(s.pattern, pu * invScale, pv * invScale);
            }

            if (fog.enabled) {
                float f = (z - fog.start) / fogRange;
                if (f > 0.0f) {
                    if (f > 1.0f) f = 1.0f;
                    color = color + (fog.color - color) * f;
                }
            }

            fb.invDepth[idx] = iz;
            fb.pixels[idx] = {toByte(color.x), toByte(color.y), toByte(color.z)};
            fb.tags[idx] = s.tag;
        }
    }
}

void Rasterizer::drawPoint(Framebuffer& fb, const Vector3& view, float size,
                           const Vector3& color, uint8_t tag) const {
    if (view.z > -projection.nearPlane)
        return;

    float iz = 1.0f / -view.z;
    float sx = (view.x * projection.fx * iz * 0.5f + 0.5f) * fb.width;
    float sy = (0.5f - view.y * projection.fy * iz * 0.5f) * fb.height;
    float half = std::max(0.5f, size * projection.fy * iz * 0.25f * fb.height);
    half = std::min(half, fb.height * 0.08f);

    if (sx + half < 0 || sy + half < 0 || sx - half > fb.width || sy - half > fb.height)
        return;

    int x0 = std::max(0, static_cast<int>(sx - half));
    int x1 = std::min(fb.width - 1, static_cast<int>(sx + half));
    int y0 = std::max(0, static_cast<int>(sy - half));
    int y1 = std::min(fb.height - 1, static_cast<int>(sy + half));

    Pixel p{toByte(color.x), toByte(color.y), toByte(color.z)};

    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            int idx = y * fb.width + x;

            if (iz <= fb.invDepth[idx])
                continue;

            fb.invDepth[idx] = iz;
            fb.pixels[idx] = p;
            fb.tags[idx] = tag;
        }
    }
}

}
