#pragma once

#include <cstdint>
#include <vector>

#include "Audio.hpp"

namespace ASCIIEngine {

// Genera un efecto de sonido (mono, 16 bits) a la frecuencia pedida.
std::vector<int16_t> synthesize(Sfx id, int sampleRate);

}
