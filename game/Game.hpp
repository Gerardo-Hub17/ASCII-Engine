#pragma once

#include <vector>

#include "assets/Level.hpp"
#include "core/Input.hpp"
#include "renderer/CellBuffer.hpp"
#include "renderer/Framebuffer.hpp"
#include "renderer/Rasterizer.hpp"
#include "math/Matrix4.hpp"

namespace ASCIIEngine {

class Game {
public:
    void start(const Level* level);
    void update(const InputState& input, float dt);

    void renderWorld(Framebuffer& fb, float aspect) const;
    void renderHud(CellBuffer& cells, const FontLibrary& fonts) const;

    int kills() const { return kills_; }
    float health() const { return health_; }
    int wave() const { return wave_; }
    size_t enemiesAlive() const { return enemies_.size(); }
    const Vector3& position() const { return position_; }

private:
    struct Enemy {
        int type;
        Vector3 position;
        float health;
        float yaw = 0;
        float attackTimer = 0.5f;
        float flash = 0;
        float fall = 0;
    };

    struct Particle {
        Vector3 position;
        Vector3 velocity;
        Vector3 color;
        float life;
        float size;
        float gravity;
        uint8_t tag;
    };

    const Level* level_ = nullptr;

    Vector3 position_;
    Vector3 velocity_;
    float yaw_ = 0, pitch_ = 0;
    float health_ = 100;
    float stamina_ = 3;
    bool grounded_ = false;
    bool sliding_ = false;
    bool slamming_ = false;
    Vector3 wallNormal_;
    float wallTimer_ = 0;
    int wallJumps_ = 0;
    float dashTimer_ = 0;
    Vector3 dashDirection_;

    int weapon_ = 0;
    float cooldown_ = 0;
    float muzzle_ = 0;
    float recoil_ = 0;
    float bob_ = 0;
    float hurt_ = 0;
    float shake_ = 0;
    float time_ = 0;

    float style_ = 0;
    int kills_ = 0;
    int wave_ = 1;
    float waveTimer_ = 0;
    uint32_t random_ = 0x1234567u;

    InputState previous_;
    std::vector<Enemy> enemies_;
    std::vector<Particle> particles_;
    uint8_t particleTag_ = 0;

    float randomUnit();  // 0..1
    void spawnWave();
    void movePlayer(const InputState& input, float dt);
    void updateEnemies(float dt);
    void fire();
    void burst(const Vector3& at, const Vector3& color, int count, float speed, float size);

    // Mueve una caja (pies en p) chocando con los solidos.
    // Devuelve true si toco el suelo; 'wall' recibe la normal de la pared.
    bool moveBox(Vector3& p, const Vector3& delta, float radius, float height,
                 Vector3* wall, bool* ceiling) const;

    float eyeHeight() const { return sliding_ ? 0.8f : 1.55f; }
    Vector3 forward() const;
};

}
