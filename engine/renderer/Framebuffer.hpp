#pragma once

#include <cstdint>
#include <vector>

namespace ASCIIEngine {

struct Pixel {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
};

class Framebuffer {
public:
    int width;
    int height;

    std::vector<Pixel> pixels;

    Framebuffer(int w, int h)
        : width(w),
          height(h),
          pixels(w * h) {}

    void clear(Pixel color) {
        for (auto& pixel : pixels)
            pixel = color;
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
