#pragma once

#include <vector>

#include "assets/Level.hpp"
#include "math/Vector3.hpp"

namespace ASCIIEngine {

// Mapa de navegacion para los enemigos: una grilla sobre el suelo del nivel que
// se construye una sola vez a partir de las cajas solidas. Cada cuadro (cada
// ~0.25 s) se calcula UN campo de distancias hacia el jugador, y todos los
// enemigos lo siguen cuesta abajo, asi que el costo no crece con su numero.
class Navigation {
public:
    // radius: radio del enemigo; maxStep: altura que puede saltar sin rodear;
    // headroom: debajo de esa altura una caja bloquea (plataformas altas no).
    void build(const std::vector<Box>& solids, float radius, float maxStep, float headroom,
               float cellSize = 0.75f);

    // Recalcula el campo si el objetivo cambio de celda o paso `interval` segundos.
    void update(const Vector3& target, float dt, float interval = 0.25f);

    // Fuerza un recalculo en la proxima llamada a update (tras un rato sin usar el campo).
    void invalidate() { timer_ = 1e9f; }

    // Hasta donde se calcula el campo (celdas de recorrido): en niveles largos evita
    // inundar todo el mapa. Mas alla, los enemigos van en linea recta.
    void setHorizon(float cells) { horizon_ = cells; }

    // Direccion horizontal (normalizada) para ir de `from` al objetivo evitando
    // obstaculos. `reachable` es falso si no hay camino (se devuelve la recta).
    Vector3 steer(const Vector3& from, bool* reachable = nullptr) const;

    // Hay linea recta libre entre dos puntos (a nivel del suelo)?
    bool clear(const Vector3& a, const Vector3& b) const;

    bool walkable(float x, float z) const;
    int width() const { return width_; }
    int height() const { return height_; }
    int freeCells() const;
    float distanceTo(const Vector3& from) const;   // metros de camino, o -1

private:
    int cellX(float x) const;
    int cellZ(float z) const;
    bool free(int x, int z) const;
    bool nearestFree(int& x, int& z, int maxRing) const;
    void flood(int sx, int sz);

    float cell_ = 0.75f, minX_ = 0, minZ_ = 0;
    int width_ = 0, height_ = 0;
    std::vector<unsigned char> blocked_;
    std::vector<float> field_;
    Vector3 target_;
    int sourceX_ = -1000, sourceZ_ = -1000;
    float timer_ = 1e9f;
    float horizon_ = 1e9f;
    bool built_ = false;
};

}
