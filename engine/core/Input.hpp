#pragma once

#include <string>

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
    bool slide = false;   // en el suelo: deslizar; en el aire: golpe hacia abajo
    bool swap = false;
    bool reload = false;
    bool skip = false;    // omitir el tutorial
};

// Acciones que el tutorial puede resaltar.
enum class ActionId { None = -1, Move, Look, Fire, Jump, Dash, Slide, Swap, Reload };

// Como se llama cada control en la plataforma/mando actual. Aparecen en el
// tutorial en lugar de {move}, {fire}, etc.
struct ControlLabels {
    std::string move = "WASD";
    std::string look = "IJKL";
    std::string fire = "F";
    std::string jump = "ESPACIO";
    std::string dash = "E";
    std::string slide = "C";
    std::string swap = "Q";
    std::string reload = "R";
    std::string skip = "P";

    const std::string& label(ActionId a) const {
        switch (a) {
        case ActionId::Move: return move;
        case ActionId::Look: return look;
        case ActionId::Fire: return fire;
        case ActionId::Jump: return jump;
        case ActionId::Dash: return dash;
        case ActionId::Slide: return slide;
        case ActionId::Swap: return swap;
        case ActionId::Reload: return reload;
        default: return skip;
        }
    }
};

}
