#pragma once

#include "Framebuffer.hpp"
#include "../math/Vector3.hpp"

namespace ASCIIEngine {

enum class Pattern : uint8_t { None, Grid, Brick, Noise, Stripes };

// Como se pinta una superficie (comun a todo el triangulo).
struct Surface {
    Pattern pattern = Pattern::None;
    float patternScale = 2.0f;
    uint8_t tag = 0;
    bool doubleSided = false;
};

struct RasterVertex {
    Vector3 view;    // espacio de camara (-Z hacia delante)
    Vector3 world;   // usado por los patrones
    Vector3 color;   // ya iluminado, 0..1 (puede pasarse de 1)
};

struct Projection {
    float fx = 1.0f;
    float fy = 1.0f;
    float nearPlane = 0.08f;
};

struct Fog {
    Vector3 color;
    float start = 10.0f;
    float end = 60.0f;
    bool enabled = true;
};

class Rasterizer {
public:
    Projection projection;
    Fog fog;

    // axis: eje dominante de la normal en mundo (0=x, 1=y, 2=z).
    void drawTriangle(Framebuffer& fb, const RasterVertex& a,
                      const RasterVertex& b, const RasterVertex& c,
                      const Surface& surface, int axis) const;

    // Cuadrado de lado 'size' (mundo) centrado en un punto de camara.
    void drawPoint(Framebuffer& fb, const Vector3& view, float size,
                   const Vector3& color, uint8_t tag) const;

private:
    void fill(Framebuffer& fb, const RasterVertex& a, const RasterVertex& b,
              const RasterVertex& c, const Surface& s, int axis) const;
};

inline uint8_t toByte(float v) {
    if (v <= 0.0f) return 0;
    if (v >= 1.0f) return 255;
    return static_cast<uint8_t>(v * 255.0f + 0.5f);
}

}
