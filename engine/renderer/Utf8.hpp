#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ASCIIEngine {

// Decodifica UTF-8 (los archivos de texto del motor estan en UTF-8).
inline std::vector<uint32_t> utf8Decode(const std::string& s) {
    std::vector<uint32_t> out;
    out.reserve(s.size());

    for (size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        uint32_t cp = c;
        int extra = 0;

        if (c >= 0xF0) { cp = c & 0x07; extra = 3; }
        else if (c >= 0xE0) { cp = c & 0x0F; extra = 2; }
        else if (c >= 0xC0) { cp = c & 0x1F; extra = 1; }

        ++i;

        for (int k = 0; k < extra && i < s.size(); ++k, ++i)
            cp = (cp << 6) | (static_cast<unsigned char>(s[i]) & 0x3F);

        out.push_back(cp);
    }

    return out;
}

}
