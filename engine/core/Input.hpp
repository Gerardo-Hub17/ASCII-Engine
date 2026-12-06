#pragma once

namespace ASCIIEngine {

// Estado de los controles, independiente de la plataforma.
struct InputState {
    float moveX = 0;      // -1 izquierda .. 1 derecha
    float moveY = 0;      // -1 atras .. 1 adelante
    float turn = 0;       // radianes a girar este cuadro (+ = derecha)
    float lookUp = 0;     // radianes este cuadro (+ = arriba)
    bool jump = false;
    bool fire = false;
    bool dash = false;
    bool slide = false;   // en el aire: golpe hacia abajo
    bool swap = false;
};

}
