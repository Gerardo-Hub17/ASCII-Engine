#pragma once

#include <string>
#include <vector>

#include "../core/Input.hpp"
#include "../math/Vector3.hpp"

namespace ASCIIEngine {

enum class GoalKind {
    Wait,      // segundos
    Move,      // segundos moviendose
    Look,      // radianes girados
    Jump,
    Dash,
    Slide,
    Slam,
    WallJump,
    Pad,
    Fire,
    Reload,
    Swap,
    Kill,      // bajas desde que empezo el paso
    Punch,     // golpes de puño que conectan
    Grab,      // enemigos agarrados
    Throw,     // enemigos lanzados
    Pickup     // paquetes de balas recogidos
};

struct TutorialSpawn {
    std::string type;
    Vector3 position;
};

struct TutorialStep {
    std::string id;
    std::string title;
    std::vector<std::string> lines;
    ActionId highlight = ActionId::None;
    std::string enemy;                 // muestra la ficha de este enemigo
    GoalKind goal = GoalKind::Wait;
    float amount = 3.0f;
    bool killAll = false;              // Kill = todos los que aparecen en el paso
    std::vector<TutorialSpawn> spawns;
    std::string weapon;                // fuerza esta arma al empezar
    bool heal = false;
    bool refill = false;               // cargadores y reserva al maximo
    bool ammoEmpty = false;            // deja todas las armas sin una bala
    bool keep = false;                 // no retira a los enemigos del paso anterior
    std::string banner;                // cartel grande al empezar el paso
};

struct TutorialScript {
    std::string path;
    std::vector<TutorialStep> steps;

    bool parse(const std::string& text, const std::string& name, std::string& error);
};

}
