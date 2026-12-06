#include "Game.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ASCIIEngine {

namespace {

constexpr float PI = 3.14159265f;
constexpr float PLAYER_RADIUS = 0.35f;
constexpr float PLAYER_HEIGHT = 1.7f;
constexpr float ENEMY_RADIUS = 0.45f;
constexpr float ENEMY_HEIGHT = 1.8f;
constexpr float VFOV = 75.0f * PI / 180.0f;

// Distancia de entrada de un rayo en una caja, o -1 si no la toca.
float rayBox(const Vector3& o, const Vector3& d, const Box& b) {
    float tmin = 0.0f, tmax = 1e9f;
    const float origin[3] = {o.x, o.y, o.z};
    const float dir[3] = {d.x, d.y, d.z};
    const float lo[3] = {b.min.x, b.min.y, b.min.z};
    const float hi[3] = {b.max.x, b.max.y, b.max.z};

    for (int i = 0; i < 3; ++i) {
        if (std::fabs(dir[i]) < 1e-7f) {
            if (origin[i] < lo[i] || origin[i] > hi[i])
                return -1;
            continue;
        }

        float a = (lo[i] - origin[i]) / dir[i];
        float c = (hi[i] - origin[i]) / dir[i];

        if (a > c)
            std::swap(a, c);

        tmin = std::max(tmin, a);
        tmax = std::min(tmax, c);

        if (tmin > tmax)
            return -1;
    }

    return tmin;
}

bool overlaps(const Vector3& p, float radius, float height, const Box& b) {
    return p.x + radius > b.min.x && p.x - radius < b.max.x &&
           p.y + height > b.min.y && p.y < b.max.y &&
           p.z + radius > b.min.z && p.z - radius < b.max.z;
}

Pixel rgb(int r, int g, int b) {
    return {static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b)};
}

const char* styleRank(float s, Pixel& color) {
    if (s >= 330) { color = rgb(255, 60, 60);   return "SSS"; }
    if (s >= 250) { color = rgb(255, 110, 40);  return "SS"; }
    if (s >= 180) { color = rgb(255, 170, 30);  return "S"; }
    if (s >= 120) { color = rgb(255, 235, 60);  return "A"; }
    if (s >= 70)  { color = rgb(120, 255, 90);  return "B"; }
    if (s >= 30)  { color = rgb(80, 220, 255);  return "C"; }
    color = rgb(150, 150, 255);
    return "D";
}

}

void Game::start(const Level* level) {
    *this = Game{};
    level_ = level;
    position_ = level->spawn;
    yaw_ = level->spawnYaw;
    spawnWave();

    // Las particulas usan la fuente del material "blood", si existe.
    int m = level->findMaterial("blood");
    particleTag_ = m >= 0 ? level->materials[m].surface.tag : 0;
}

float Game::randomUnit() {
    random_ ^= random_ << 13;
    random_ ^= random_ >> 17;
    random_ ^= random_ << 5;
    return static_cast<float>(random_ & 0xFFFFFF) / 16777215.0f;
}

void Game::spawnWave() {
    int copies = 1 + (wave_ - 1) / 2;
    copies = std::min(copies, 3);

    for (int c = 0; c < copies; ++c) {
        for (const EnemySpawn& s : level_->enemies) {
            Enemy e;
            e.type = s.type;
            e.position = s.position + Vector3(c * 1.2f, 0, c * 0.9f);
            e.health = level_->enemyTypes[s.type].health;
            enemies_.push_back(e);
        }
    }
}

Vector3 Game::forward() const {
    return {-std::sin(yaw_) * std::cos(pitch_),
            std::sin(pitch_),
            -std::cos(yaw_) * std::cos(pitch_)};
}

bool Game::moveBox(Vector3& p, const Vector3& delta, float radius, float height,
                   Vector3* wall, bool* ceiling) const {
    bool ground = false;

    // Pasos pequenos para no atravesar paredes al ir muy rapido.
    int steps = 1 + static_cast<int>(delta.length() / 0.25f);
    Vector3 d = delta * (1.0f / steps);

    for (int s = 0; s < steps; ++s) {
        p.x += d.x;
        for (const Box& b : level_->solids) {
            if (!overlaps(p, radius, height, b))
                continue;
            p.x = d.x > 0 ? b.min.x - radius : b.max.x + radius;
            if (wall) *wall = {d.x > 0 ? -1.0f : 1.0f, 0, 0};
        }

        p.z += d.z;
        for (const Box& b : level_->solids) {
            if (!overlaps(p, radius, height, b))
                continue;
            p.z = d.z > 0 ? b.min.z - radius : b.max.z + radius;
            if (wall) *wall = {0, 0, d.z > 0 ? -1.0f : 1.0f};
        }

        p.y += d.y;
        for (const Box& b : level_->solids) {
            if (!overlaps(p, radius, height, b))
                continue;
            if (d.y <= 0) {
                p.y = b.max.y;
                ground = true;
            } else {
                p.y = b.min.y - height;
                if (ceiling) *ceiling = true;
            }
        }
    }

    return ground;
}

void Game::movePlayer(const InputState& input, float dt) {
    yaw_ -= input.turn;
    pitch_ = std::max(-1.4f, std::min(1.4f, pitch_ + input.lookUp));

    Vector3 ahead(-std::sin(yaw_), 0, -std::cos(yaw_));
    Vector3 right(std::cos(yaw_), 0, -std::sin(yaw_));
    Vector3 wish = ahead * input.moveY + right * input.moveX;

    if (wish.length() > 1.0f)
        wish = wish.normalized();

    bool jumpPressed = input.jump && !previous_.jump;
    bool dashPressed = input.dash && !previous_.dash;
    bool slidePressed = input.slide && !previous_.slide;

    stamina_ = std::min(3.0f, stamina_ + dt * 0.7f);

    if (dashPressed && stamina_ >= 1.0f) {
        stamina_ -= 1.0f;
        dashTimer_ = 0.16f;
        dashDirection_ = wish.length() > 0.1f ? wish.normalized() : ahead;
    }

    if (slidePressed && !grounded_)
        slamming_ = true;

    sliding_ = input.slide && grounded_;

    if (dashTimer_ > 0) {
        dashTimer_ -= dt;
        velocity_.x = dashDirection_.x * 26.0f;
        velocity_.z = dashDirection_.z * 26.0f;
        velocity_.y = 0;
    } else {
        float speed = sliding_ ? 14.0f : 9.0f;
        Vector3 target = (sliding_ && wish.length() < 0.1f) ? ahead * speed : wish * speed;
        float k = std::min(1.0f, dt * (grounded_ ? 12.0f : 3.0f));
        velocity_.x += (target.x - velocity_.x) * k;
        velocity_.z += (target.z - velocity_.z) * k;
        velocity_.y -= 23.0f * dt;
    }

    if (slamming_)
        velocity_.y = -32.0f;

    if (jumpPressed) {
        if (grounded_) {
            velocity_.y = 8.5f;
        } else if (wallTimer_ > 0 && wallJumps_ < 3) {
            velocity_.y = 8.5f;
            velocity_.x = wallNormal_.x * 10.0f;
            velocity_.z = wallNormal_.z * 10.0f;
            wallTimer_ = 0;
            ++wallJumps_;
        }
    }

    Vector3 wall;
    bool ceiling = false;
    bool wasSlamming = slamming_;
    grounded_ = moveBox(position_, velocity_ * dt, PLAYER_RADIUS, PLAYER_HEIGHT,
                        &wall, &ceiling);

    wallTimer_ = std::max(0.0f, wallTimer_ - dt);

    if (wall.length() > 0) {
        wallNormal_ = wall;
        wallTimer_ = 0.18f;
    }

    if (ceiling && velocity_.y > 0)
        velocity_.y = 0;

    if (grounded_) {
        velocity_.y = 0;
        wallJumps_ = 0;
        slamming_ = false;

        if (wasSlamming) {
            shake_ = 0.3f;
            burst(position_, {1.0f, 0.75f, 0.2f}, 30, 7.0f, 0.12f);

            for (Enemy& e : enemies_)
                if ((e.position - position_).length() < 4.0f) {
                    e.fall = 8.0f;
                    e.health -= 1.0f;
                    e.flash = 0.15f;
                }
        }
    }

    for (const JumpPad& pad : level_->jumpPads) {
        Vector3 d = position_ - pad.position;

        if (std::fabs(d.x) < 1.0f && std::fabs(d.z) < 1.0f && std::fabs(d.y) < 0.4f) {
            velocity_.y = pad.power;
            grounded_ = false;
        }
    }

    if (position_.y < -20.0f) {
        position_ = level_->spawn;
        velocity_ = {};
        health_ -= 25;
    }

    if (grounded_ && wish.length() > 0.1f && !sliding_)
        bob_ += dt * 11.0f;
}

void Game::burst(const Vector3& at, const Vector3& color, int count, float speed, float size) {
    for (int i = 0; i < count && particles_.size() < 500; ++i) {
        Vector3 v(randomUnit() * 2 - 1, randomUnit() * 1.6f - 0.4f, randomUnit() * 2 - 1);
        Particle p;
        p.position = at;
        p.velocity = v * (speed * (0.4f + randomUnit()));
        p.color = color * (0.6f + randomUnit() * 0.5f);
        p.life = 0.35f + randomUnit() * 0.7f;
        p.size = size * (0.6f + randomUnit());
        p.gravity = 16.0f;
        p.tag = particleTag_;
        particles_.push_back(p);
    }
}

void Game::fire() {
    const WeaponType& w = level_->weapons[weapon_];
    cooldown_ = w.cooldown;
    muzzle_ = 0.07f;
    recoil_ = 1.0f;

    Vector3 origin = position_ + Vector3(0, eyeHeight(), 0);
    Vector3 aim = forward();
    Vector3 right = Vector3::cross(aim, {0, 1, 0}).normalized();
    Vector3 up = Vector3::cross(right, aim);

    for (int pellet = 0; pellet < w.pellets; ++pellet) {
        Vector3 dir = (aim + right * ((randomUnit() * 2 - 1) * w.spread) +
                       up * ((randomUnit() * 2 - 1) * w.spread)).normalized();
        float wallDistance = 80.0f;

        for (const Box& b : level_->solids) {
            float t = rayBox(origin, dir, b);
            if (t >= 0 && t < wallDistance)
                wallDistance = t;
        }

        Enemy* victim = nullptr;
        float distance = wallDistance;

        for (Enemy& e : enemies_) {
            if (e.health <= 0)
                continue;

            Box b{e.position - Vector3(ENEMY_RADIUS, 0, ENEMY_RADIUS),
                  e.position + Vector3(ENEMY_RADIUS, ENEMY_HEIGHT, ENEMY_RADIUS)};
            float t = rayBox(origin, dir, b);

            if (t >= 0 && t < distance) {
                distance = t;
                victim = &e;
            }
        }

        Vector3 hit = origin + dir * distance;

        if (victim) {
            victim->health -= w.damage;
            victim->flash = 0.1f;
            burst(hit, {1.0f, 0.04f, 0.02f}, 6, 4.0f, 0.1f);
        } else if (distance < 80.0f) {
            burst(hit - dir * 0.1f, {1.0f, 0.8f, 0.3f}, 4, 2.5f, 0.05f);
        }

        // Estela del disparo.
        for (float t = 1.5f; t < distance && particles_.size() < 500; t += 1.4f) {
            Particle p;
            p.position = origin + dir * t - up * (0.25f / (1.0f + t));
            p.color = {1.0f, 0.9f, 0.4f};
            p.life = 0.05f;
            p.size = 0.04f;
            p.gravity = 0;
            p.tag = particleTag_;
            particles_.push_back(p);

            if (w.pellets > 1)
                break;
        }
    }
}

void Game::updateEnemies(float dt) {
    for (size_t i = 0; i < enemies_.size(); ++i) {
        Enemy& e = enemies_[i];
        const EnemyType& type = level_->enemyTypes[e.type];

        e.flash = std::max(0.0f, e.flash - dt);
        e.attackTimer = std::max(0.0f, e.attackTimer - dt);

        Vector3 to = position_ - e.position;
        Vector3 flat(to.x, 0, to.z);
        float distance = flat.length();
        Vector3 move;

        if (distance > 0.001f) {
            e.yaw = std::atan2(-flat.x, -flat.z);

            if (distance > 1.2f)
                move = flat.normalized() * type.speed;
        }

        // No se amontonan unos encima de otros.
        for (size_t j = 0; j < enemies_.size(); ++j) {
            if (i == j)
                continue;

            Vector3 away = e.position - enemies_[j].position;
            away.y = 0;
            float d = away.length();

            if (d > 0.001f && d < 1.1f)
                move += away.normalized() * (3.0f * (1.1f - d));
        }

        e.fall -= 23.0f * dt;
        Vector3 wall;
        bool ground = moveBox(e.position, Vector3(move.x, e.fall, move.z) * dt,
                              ENEMY_RADIUS, ENEMY_HEIGHT, &wall, nullptr);

        if (ground)
            e.fall = wall.length() > 0 ? 7.5f : 0.0f;

        if (distance < 1.6f && std::fabs(to.y) < 1.8f && e.attackTimer <= 0 &&
            dashTimer_ <= 0) {
            health_ -= type.damage;
            hurt_ = 0.35f;
            shake_ = 0.2f;
            style_ *= 0.5f;
            e.attackTimer = 1.0f;
        }

        if (e.position.y < -20.0f)
            e.health = 0;
    }

    for (size_t i = 0; i < enemies_.size();) {
        Enemy& e = enemies_[i];

        if (e.health > 0) {
            ++i;
            continue;
        }

        const EnemyType& type = level_->enemyTypes[e.type];
        Vector3 center = e.position + Vector3(0, 1.0f, 0);

        burst(center, {0.95f, 0.02f, 0.02f}, 60, 6.5f, 0.17f);
        ++kills_;
        style_ = std::min(400.0f, style_ + type.score * (grounded_ ? 1.0f : 1.6f));

        // La sangre cura: premio por pelear de cerca.
        if ((position_ - e.position).length() < 6.0f)
            health_ = std::min(100.0f, health_ + 15.0f);

        enemies_.erase(enemies_.begin() + i);
    }
}

void Game::update(const InputState& input, float dt) {
    if (!level_)
        return;

    dt = std::max(0.0f, std::min(dt, 0.05f));
    time_ += dt;
    hurt_ = std::max(0.0f, hurt_ - dt);
    shake_ = std::max(0.0f, shake_ - dt);
    muzzle_ = std::max(0.0f, muzzle_ - dt);
    cooldown_ = std::max(0.0f, cooldown_ - dt);
    recoil_ = std::max(0.0f, recoil_ - dt * 5.0f);
    style_ = std::max(0.0f, style_ - dt * 8.0f);

    if (health_ <= 0) {
        // Un disparo nuevo (no mantenido) reinicia.
        if (input.fire && !previous_.fire && hurt_ <= 0) {
            const Level* level = level_;
            start(level);
        }

        previous_ = input;
        return;
    }

    if (input.swap && !previous_.swap) {
        weapon_ = (weapon_ + 1) % static_cast<int>(level_->weapons.size());
        cooldown_ = 0.2f;
        recoil_ = 1.0f;
    }

    movePlayer(input, dt);

    if (input.fire && cooldown_ <= 0)
        fire();

    updateEnemies(dt);

    for (size_t i = 0; i < particles_.size();) {
        Particle& p = particles_[i];
        p.life -= dt;
        p.velocity.y -= p.gravity * dt;
        p.position += p.velocity * dt;

        if (p.life <= 0) {
            p = particles_.back();
            particles_.pop_back();
        } else {
            ++i;
        }
    }

    if (enemies_.empty() && !level_->enemies.empty()) {
        waveTimer_ += dt;

        if (waveTimer_ > 2.5f) {
            waveTimer_ = 0;
            ++wave_;
            spawnWave();
        }
    }

    if (health_ <= 0) {
        health_ = 0;
        hurt_ = 0.8f;
    }

    previous_ = input;
}

void Game::renderWorld(Framebuffer& fb, float aspect) const {
    if (!level_)
        return;

    float jitter = shake_ > 0 ? std::sin(time_ * 90.0f) * shake_ * 0.08f : 0.0f;
    float bobY = std::sin(bob_) * 0.045f;
    Vector3 eye = position_ + Vector3(0, eyeHeight() + bobY + jitter, 0);

    Rasterizer raster;
    raster.fog = level_->fog;
    raster.projection.fy = 1.0f / std::tan(VFOV * 0.5f);
    raster.projection.fx = raster.projection.fy / aspect;

    Matrix4 view = Matrix4::rotationX(-pitch_) * Matrix4::rotationY(-yaw_) *
                   Matrix4::translation(-eye);
    Matrix4 camera = Matrix4::rotationY(yaw_) * Matrix4::rotationX(pitch_);

    // --- Cielo ---
    Vector3 cx(camera.m[0], camera.m[1], camera.m[2]);
    Vector3 cy(camera.m[4], camera.m[5], camera.m[6]);
    Vector3 cz(camera.m[8], camera.m[9], camera.m[10]);

    for (int y = 0; y < fb.height; ++y) {
        float ny = (1.0f - 2.0f * (y + 0.5f) / fb.height) / raster.projection.fy;

        for (int x = 0; x < fb.width; ++x) {
            float nx = (2.0f * (x + 0.5f) / fb.width - 1.0f) / raster.projection.fx;
            Vector3 d = (cx * nx + cy * ny - cz).normalized();
            float h = std::max(0.0f, std::min(1.0f, d.y * 1.8f));
            Vector3 c = level_->skyHorizon +
                        (level_->skyTop - level_->skyHorizon) * std::sqrt(h);

            // Brasas fijas en el cielo.
            uint32_t k = static_cast<uint32_t>(static_cast<int>(d.x * 90.0f) + 128) * 73856093u ^
                         static_cast<uint32_t>(static_cast<int>(d.y * 90.0f) + 128) * 19349663u ^
                         static_cast<uint32_t>(static_cast<int>(d.z * 90.0f) + 128) * 83492791u;

            if (((k >> 7) % 211u) == 0 && d.y > 0.05f)
                c += Vector3(0.75f, 0.4f, 0.2f);

            int idx = y * fb.width + x;
            fb.pixels[idx] = {toByte(c.x), toByte(c.y), toByte(c.z)};
            fb.invDepth[idx] = 0.0f;
            fb.tags[idx] = static_cast<uint8_t>(level_->skyFont);
        }
    }

    // --- Geometria estatica ---
    Vector3 flashPos = eye + forward() * 1.5f;
    bool flashing = muzzle_ > 0;

    for (const BakedTriangle& t : level_->geometry) {
        const Material& m = level_->materials[t.material];
        RasterVertex v[3];
        int left = 0, right = 0, above = 0, below = 0, behind = 0;

        for (int i = 0; i < 3; ++i) {
            v[i].world = t.p[i];
            v[i].view = view.transformPoint(t.p[i]);

            float z = -v[i].view.z;
            float sx = v[i].view.x * raster.projection.fx;
            float sy = v[i].view.y * raster.projection.fy;
            if (z <= raster.projection.nearPlane) ++behind;
            if (sx < -z) ++left;
            if (sx > z) ++right;
            if (sy > z) ++above;
            if (sy < -z) ++below;
        }

        if (behind == 3 || left == 3 || right == 3 || above == 3 || below == 3)
            continue;

        for (int i = 0; i < 3; ++i) {
            v[i].color = t.color[i];

            if (flashing) {
                float d = (t.p[i] - flashPos).length();

                if (d < 9.0f)
                    v[i].color += m.color.mul({1.0f, 0.7f, 0.3f}) * ((1.0f - d / 9.0f) * 1.2f);
            }
        }

        raster.drawTriangle(fb, v[0], v[1], v[2], m.surface, t.axis);
    }

    // --- Enemigos ---
    auto drawMesh = [&](const Mesh& mesh, const Matrix4& toWorld, const Matrix4& toView,
                        float flash, float depthScale, bool viewSpace) {
        for (const Triangle& t : mesh.triangles) {
            const Material& m = level_->materials[t.material];
            RasterVertex v[3];
            Vector3 w[3];

            for (int i = 0; i < 3; ++i) {
                w[i] = toWorld.transformPoint(t.p[i]);
                v[i].view = viewSpace ? w[i] * depthScale : toView.transformPoint(w[i]);
                v[i].world = t.p[i];
            }

            Vector3 n = Vector3::cross(w[1] - w[0], w[2] - w[0]).normalized();

            for (int i = 0; i < 3; ++i) {
                Vector3 albedo = m.color.mul(t.color[i]);

                if (viewSpace) {
                    float key = std::max(0.0f, Vector3::dot(n, Vector3(-0.4f, 0.7f, 0.6f).normalized()));
                    v[i].color = albedo * (0.45f + key * 0.85f + (flashing ? 0.8f : 0.0f) + m.emissive);
                } else {
                    v[i].color = level_->shade(w[i], n, albedo, m.emissive);
                }

                if (flash > 0)
                    v[i].color += Vector3(0.9f, 0.9f, 0.9f);
            }

            raster.drawTriangle(fb, v[0], v[1], v[2], m.surface, 2);
        }
    };

    for (const Enemy& e : enemies_) {
        const Mesh& mesh = level_->meshes[level_->enemyTypes[e.type].mesh];
        float sway = std::sin(time_ * 8.0f + e.position.x * 3.0f) * 0.05f;
        Matrix4 model = Matrix4::translation(e.position + Vector3(0, std::fabs(sway), 0)) *
                        Matrix4::rotationY(e.yaw);
        drawMesh(mesh, model, view, e.flash, 1.0f, false);
    }

    // --- Particulas ---
    for (const Particle& p : particles_)
        raster.drawPoint(fb, view.transformPoint(p.position), p.size, p.color, p.tag);

    // --- Arma en primera persona ---
    if (health_ > 0) {
        const Mesh& mesh = level_->meshes[level_->weapons[weapon_].mesh];
        Matrix4 model = Matrix4::translation({0.38f + std::cos(bob_ * 0.5f) * 0.015f,
                                              -0.37f + std::sin(bob_) * 0.012f,
                                              -0.88f + recoil_ * 0.12f}) *
                        Matrix4::rotationY(0.12f) * Matrix4::rotationX(recoil_ * 0.35f);

        raster.fog.enabled = false;
        // Escalar en espacio de camara no cambia la silueta, pero evita que
        // el arma se hunda en las paredes.
        drawMesh(mesh, model, view, 0.0f, 0.3f, true);
    }
}

void Game::renderHud(CellBuffer& cells, const FontLibrary& fonts) const {
    if (!level_ || cells.cols < 20 || cells.rows < 10)
        return;

    const int cols = cells.cols, rows = cells.rows;
    int gothic = fonts.find("gothic");

    if (gothic < 0)
        gothic = 0;

    // Tinte rojo en los bordes al recibir dano.
    if (hurt_ > 0) {
        float strength = std::min(1.0f, hurt_ * 2.5f);

        for (int y = 0; y < rows; ++y) {
            for (int x = 0; x < cols; ++x) {
                float dx = (x - cols * 0.5f) / (cols * 0.5f);
                float dy = (y - rows * 0.5f) / (rows * 0.5f);
                float k = std::max(0.0f, std::min(1.0f, (dx * dx + dy * dy - 0.25f))) * strength;
                Cell& c = cells.cells[y * cols + x];
                c.bg.r = static_cast<uint8_t>(c.bg.r + (200 - c.bg.r) * k);
                c.bg.g = static_cast<uint8_t>(c.bg.g * (1 - k));
                c.bg.b = static_cast<uint8_t>(c.bg.b * (1 - k));
            }
        }
    }

    if (health_ <= 0) {
        const std::string title = "MUERTO";
        cells.printBig(fonts, gothic, cols / 2 - static_cast<int>(title.size()) * 7 / 2,
                       rows / 2 - 5, title, rgb(255, 40, 30), fonts.textGlyph(0, '#'));
        cells.print(fonts, 0, cols / 2 - 12, rows / 2 + 3,
                    "DISPARA PARA VOLVER", rgb(255, 220, 200));
        return;
    }

    cells.put(cols / 2, rows / 2, fonts.textGlyph(0, '+'), rgb(255, 255, 255));

    if (muzzle_ > 0)
        cells.put(cols / 2, rows / 2, fonts.textGlyph(0, 'X'), rgb(255, 230, 90));

    char line[64];
    std::snprintf(line, sizeof(line), "HP %3d ", static_cast<int>(health_ + 0.5f));
    cells.print(fonts, 0, 2, rows - 3, line, rgb(255, 255, 255));

    int bar = std::min(20, cols / 4);

    for (int i = 0; i < bar; ++i) {
        bool full = i < static_cast<int>(health_ * bar / 100.0f + 0.5f);
        cells.put(9 + i, rows - 3, fonts.textGlyph(0, full ? '#' : '.'),
                  full ? rgb(255, 50, 50) : rgb(110, 60, 60));
    }

    cells.print(fonts, 0, 2, rows - 2, "DASH", rgb(255, 255, 255));

    for (int i = 0; i < 3; ++i) {
        bool full = stamina_ >= i + 1;

        for (int j = 0; j < 4; ++j)
            cells.put(9 + i * 5 + j, rows - 2, fonts.textGlyph(0, full ? '=' : '-'),
                      full ? rgb(70, 220, 255) : rgb(60, 80, 100));
    }

    const std::string& name = level_->weapons[weapon_].name;
    cells.print(fonts, 0, cols - static_cast<int>(name.size()) - 3, rows - 2,
                name, rgb(255, 205, 90));

    std::snprintf(line, sizeof(line), "OLEADA %d   BAJAS %d", wave_, kills_);
    cells.print(fonts, 0, 2, 1, line, rgb(255, 235, 220));

    if (style_ > 1) {
        Pixel color;
        std::string rank = styleRank(style_, color);
        cells.printBig(fonts, 0, cols - static_cast<int>(rank.size()) * 7 - 2, 1,
                       rank, color, fonts.textGlyph(0, '@'));
    }
}

}
