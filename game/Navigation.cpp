#include "Navigation.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <queue>
#include <utility>

namespace ASCIIEngine {

namespace {

const float INF = 1e30f;
const int DX[8] = {1, -1, 0, 0, 1, 1, -1, -1};
const int DZ[8] = {0, 0, 1, -1, 1, -1, 1, -1};

}

void Navigation::build(const std::vector<Box>& solids, float radius, float maxStep,
                       float headroom, float cellSize) {
    built_ = false;

    if (solids.empty())
        return;

    cell_ = std::max(0.3f, cellSize);
    Vector3 lo = solids[0].min, hi = solids[0].max;

    for (const Box& b : solids) {
        lo.x = std::min(lo.x, b.min.x);
        lo.z = std::min(lo.z, b.min.z);
        hi.x = std::max(hi.x, b.max.x);
        hi.z = std::max(hi.z, b.max.z);
    }

    minX_ = lo.x;
    minZ_ = lo.z;
    width_ = std::max(1, std::min(400, static_cast<int>(std::ceil((hi.x - lo.x) / cell_))));
    height_ = std::max(1, std::min(400, static_cast<int>(std::ceil((hi.z - lo.z) / cell_))));
    blocked_.assign(static_cast<size_t>(width_) * height_, 0);
    field_.assign(blocked_.size(), INF);

    for (int z = 0; z < height_; ++z) {
        for (int x = 0; x < width_; ++x) {
            const float cx = minX_ + (x + 0.5f) * cell_;
            const float cz = minZ_ + (z + 0.5f) * cell_;
            for (const Box& b : solids) {
                // Escalones bajos se saltan, techos altos se pasan por debajo.
                if (b.max.y <= maxStep || b.min.y >= headroom)
                    continue;

                if (cx + radius > b.min.x && cx - radius < b.max.x &&
                    cz + radius > b.min.z && cz - radius < b.max.z) {
                    blocked_[static_cast<size_t>(z) * width_ + x] = 1;
                    break;
                }
            }
        }
    }

    sourceX_ = sourceZ_ = -1000;
    timer_ = 1e9f;
    built_ = true;
}

int Navigation::cellX(float x) const {
    return static_cast<int>(std::floor((x - minX_) / cell_));
}

int Navigation::cellZ(float z) const {
    return static_cast<int>(std::floor((z - minZ_) / cell_));
}

bool Navigation::free(int x, int z) const {
    return x >= 0 && z >= 0 && x < width_ && z < height_ &&
           !blocked_[static_cast<size_t>(z) * width_ + x];
}

bool Navigation::walkable(float x, float z) const {
    return built_ && free(cellX(x), cellZ(z));
}

int Navigation::freeCells() const {
    int n = 0;

    for (unsigned char b : blocked_)
        n += !b;

    return n;
}

// Busca la celda libre mas cercana en anillos crecientes.
bool Navigation::nearestFree(int& x, int& z, int maxRing) const {
    if (free(x, z))
        return true;

    for (int r = 1; r <= maxRing; ++r) {
        float bestD = INF;
        int bx = 0, bz = 0;

        for (int dz = -r; dz <= r; ++dz) {
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dz)) != r || !free(x + dx, z + dz))
                    continue;

                float d = static_cast<float>(dx * dx + dz * dz);

                if (d < bestD) {
                    bestD = d;
                    bx = x + dx;
                    bz = z + dz;
                }
            }
        }

        if (bestD < INF) {
            x = bx;
            z = bz;
            return true;
        }
    }

    return false;
}

void Navigation::flood(int sx, int sz) {
    std::fill(field_.begin(), field_.end(), INF);

    typedef std::pair<float, int> Item;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item> > open;
    field_[static_cast<size_t>(sz) * width_ + sx] = 0;
    open.push(Item(0.0f, sz * width_ + sx));

    while (!open.empty()) {
        Item top = open.top();
        open.pop();
        const int x = top.second % width_, z = top.second / width_;

        if (top.first > field_[top.second])
            continue;

        for (int k = 0; k < 8; ++k) {
            const int nx = x + DX[k], nz = z + DZ[k];

            if (!free(nx, nz))
                continue;

            // Sin cortar esquinas: en diagonal, los dos lados deben estar libres.
            if (k >= 4 && (!free(x + DX[k], z) || !free(x, z + DZ[k])))
                continue;

            const float cost = top.first + (k < 4 ? 1.0f : 1.4142f);
            const int index = nz * width_ + nx;

            if (cost < field_[index] && cost <= horizon_) {
                field_[index] = cost;
                open.push(Item(cost, index));
            }
        }
    }
}

void Navigation::update(const Vector3& target, float dt, float interval) {
    if (!built_)
        return;

    target_ = target;
    timer_ += dt;
    int sx = cellX(target.x), sz = cellZ(target.z);
    sx = std::max(0, std::min(width_ - 1, sx));
    sz = std::max(0, std::min(height_ - 1, sz));

    if (!nearestFree(sx, sz, 6))
        return;

    // Si el jugador sigue en la misma celda no hace falta recalcular tan seguido.
    const bool moved = sx != sourceX_ || sz != sourceZ_;

    if (moved ? timer_ >= interval : timer_ >= interval * 4.0f) {
        sourceX_ = sx;
        sourceZ_ = sz;
        timer_ = 0;
        flood(sx, sz);
    }
}

bool Navigation::clear(const Vector3& a, const Vector3& b) const {
    if (!built_)
        return true;

    const float dx = b.x - a.x, dz = b.z - a.z;
    const float length = std::sqrt(dx * dx + dz * dz);
    const int steps = std::max(1, static_cast<int>(length / (cell_ * 0.2f)));

    for (int i = 0; i <= steps; ++i) {
        const float t = static_cast<float>(i) / steps;

        if (!free(cellX(a.x + dx * t), cellZ(a.z + dz * t)))
            return false;
    }

    return true;
}

float Navigation::distanceTo(const Vector3& from) const {
    if (!built_ || sourceX_ < 0)
        return -1.0f;

    int x = cellX(from.x), z = cellZ(from.z);

    if (!nearestFree(x, z, 3))
        return -1.0f;

    float d = field_[static_cast<size_t>(z) * width_ + x];
    return d >= INF ? -1.0f : d * cell_;
}

Vector3 Navigation::steer(const Vector3& from, bool* reachable) const {
    Vector3 direct(target_.x - from.x, 0, target_.z - from.z);
    const float directLength = direct.length();

    if (directLength > 0.0001f)
        direct = direct * (1.0f / directLength);

    if (reachable)
        *reachable = true;

    if (!built_ || sourceX_ < 0)
        return direct;

    // Linea recta libre: ir directo (se ve natural y es lo mas barato).
    if (clear(from, target_))
        return direct;

    int x = std::max(0, std::min(width_ - 1, cellX(from.x)));
    int z = std::max(0, std::min(height_ - 1, cellZ(from.z)));

    if (!nearestFree(x, z, 3) || field_[static_cast<size_t>(z) * width_ + x] >= INF) {
        if (reachable)
            *reachable = false;

        return direct;
    }

    // Se baja por el campo y se mira hacia adelante: se elige el punto mas
    // lejano de la ruta que aun se ve en linea recta, para no ir "a saltos".
    Vector3 goal = from;
    bool have = false;
    int cx = x, cz = z;

    for (int hop = 0; hop < 10; ++hop) {
        float best = field_[static_cast<size_t>(cz) * width_ + cx];
        int bx = cx, bz = cz;

        for (int k = 0; k < 8; ++k) {
            const int nx = cx + DX[k], nz = cz + DZ[k];

            if (!free(nx, nz))
                continue;

            if (k >= 4 && (!free(cx + DX[k], cz) || !free(cx, cz + DZ[k])))
                continue;

            const float d = field_[static_cast<size_t>(nz) * width_ + nx];

            if (d < best) {
                best = d;
                bx = nx;
                bz = nz;
            }
        }

        if (bx == cx && bz == cz)
            break;

        const Vector3 center(minX_ + (bx + 0.5f) * cell_, 0, minZ_ + (bz + 0.5f) * cell_);

        if (have && !clear(from, center))
            break;

        goal = center;
        have = true;
        cx = bx;
        cz = bz;
    }

    if (!have)
        return direct;

    Vector3 d(goal.x - from.x, 0, goal.z - from.z);
    const float length = d.length();
    return length > 0.0001f ? d * (1.0f / length) : direct;
}

}
