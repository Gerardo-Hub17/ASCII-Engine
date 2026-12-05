#include <iostream>

#include "renderer/Framebuffer.hpp"
#include "renderer/ASCIIConverter.hpp"
#include "math/Vector3.hpp"
#include "math/Matrix4.hpp"

using namespace ASCIIEngine;

int main() {
    Framebuffer framebuffer(60, 30);

    framebuffer.clear({0, 0, 0});

    for (int y = 0; y < framebuffer.height; ++y) {
        for (int x = 0; x < framebuffer.width; ++x) {

            float r = float(x) / framebuffer.width;
            float g = float(y) / framebuffer.height;

            framebuffer.setPixel(x, y, {
                static_cast<uint8_t>(r * 255),
                static_cast<uint8_t>(g * 255),
                120
            });
        }
    }

    Vector3 direction(1, 2, 3);

    std::cout << "ASCII ENGINE v0.0.1\n";
    std::cout << "Vector length: "
              << direction.length() << "\n\n";

    std::cout << ASCIIConverter::convert(framebuffer);

    return 0;
}
