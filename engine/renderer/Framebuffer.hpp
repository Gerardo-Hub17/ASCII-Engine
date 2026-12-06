#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ASCIIEngine {

struct Pixel {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
};

// Bit alto del tag: la superficie dibuja contorno en sus bordes.
static constexpr uint8_t TAG_OUTLINE = 0x80;
static constexpr uint8_t TAG_FONT_MASK = 0x7F;

class Framebuffer {
public:
    int width;
    int height;

    std::vector<Pixel> pixels;
    std::vector<float> invDepth;  // 1/z. 0 = cielo, mayor = mas cerca.
    std::vector<uint8_t> tags;    // fuente de glifos + banderas

    Framebuffer(int w, int h)
        : width(w),
          height(h),
          pixels(static_cast<size_t>(w) * h),
          invDepth(static_cast<size_t>(w) * h, 0.0f),
          tags(static_cast<size_t>(w) * h, 0) {}

    void clear(Pixel color) {
        for (auto& pixel : pixels)
            pixel = color;

        clearDepth();

        for (auto& t : tags)
            t = 0;
    }

    void clearDepth() {
        for (auto& d : invDepth)
            d = 0.0f;
    }

    void setPixel(int x, int y, Pixel color) {
        if (x < 0 || y < 0 ||
            x >= width || y >= height)
            return;

        pixels[y * width + x] = color;
    }

    Pixel getPixel(int x, int y) const {
        if (x < 0 || y < 0 ||
            x >= width || y >= height)
            return {};

        return pixels[y * width + x];
    }
};

}
