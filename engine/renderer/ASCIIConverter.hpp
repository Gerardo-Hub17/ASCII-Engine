#pragma once

#include "Framebuffer.hpp"
#include <string>

namespace ASCIIEngine {

class ASCIIConverter {
private:
    static constexpr char ramp[] = " .:-=+*#%@";

public:
    static char getCharacter(Pixel p) {
        int brightness =
            (p.r * 299 +
             p.g * 587 +
             p.b * 114) / 1000;

        int index = brightness * 9 / 255;

        return ramp[index];
    }

    static std::string convert(
        const Framebuffer& fb)
    {
        std::string output;

        for (int y = 0; y < fb.height; ++y) {
            for (int x = 0; x < fb.width; ++x) {
                output += getCharacter(
                    fb.getPixel(x, y));
            }

            output += '\n';
        }

        return output;
    }
};

}
