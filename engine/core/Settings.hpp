#pragma once

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "Engine.hpp"

namespace ASCIIEngine {

// Ajustes que se recuerdan entre sesiones: un archivo de texto con dos lineas.
//   detail=3
//   mode=graphics        (o characters)
// Los backends llaman a loadSettings() tras iniciar y a saveSettings() cuando
// engine.settingsChanged() devuelve true. Si el archivo no existe, no pasa nada.

inline bool loadSettings(const std::string& path, Engine& engine) {
    std::FILE* f = std::fopen(path.c_str(), "rb");

    if (!f)
        return false;

    int detail = -1;
    int mode = -1;
    char line[96];

    while (std::fgets(line, sizeof(line), f)) {
        if (!std::strncmp(line, "detail=", 7))
            detail = std::atoi(line + 7);
        else if (!std::strncmp(line, "mode=", 5))
            mode = std::strncmp(line + 5, "graphics", 8) == 0 ? 1 : 0;
    }

    std::fclose(f);

    // Primero el modo: la cantidad de niveles depende de el.
    if (mode >= 0)
        engine.setMode(mode ? RenderMode::Graphics : RenderMode::Characters, false);

    if (detail >= 0)
        engine.setDetail(detail, false);

    engine.settingsChanged();   // lo cargado no cuenta como cambio
    return true;
}

inline bool saveSettings(const std::string& path, const Engine& engine) {
    std::FILE* f = std::fopen(path.c_str(), "wb");

    if (!f)
        return false;

    std::fprintf(f, "detail=%d\nmode=%s\n", engine.detail(),
                 engine.graphics() ? "graphics" : "characters");
    std::fclose(f);
    return true;
}

}
