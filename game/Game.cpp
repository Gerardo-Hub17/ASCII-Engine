#include "Game.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "renderer/Utf8.hpp"

namespace ASCIIEngine {

namespace {

constexpr float PI = 3.14159265f;
constexpr float PLAYER_RADIUS = 0.35f;
constexpr float PLAYER_HEIGHT = 1.7f;
constexpr float ENEMY_RADIUS = 0.45f;   // valores por defecto (un enemytype puede cambiarlos)
constexpr float ENEMY_HEIGHT = 1.8f;
constexpr float BASE_FOV = 75.0f * PI / 180.0f;
constexpr float MUZZLE_TIME = 0.08f;

inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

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

int textLength(const std::string& s) {
    return static_cast<int>(utf8Decode(s).size());
}

// Parte el texto en lineas de como mucho 'width' caracteres.
std::vector<std::string> wrap(const std::string& text, int width) {
    std::vector<std::string> lines;
    std::string line, word;

    auto flush = [&]() {
        if (!line.empty())
            lines.push_back(line);
        line.clear();
    };

    for (size_t i = 0; i <= text.size(); ++i) {
        if (i < text.size() && text[i] != ' ') {
            word += text[i];
            continue;
        }

        if (word.empty())
            continue;

        if (!line.empty() && textLength(line) + 1 + textLength(word) > width)
            flush();

        line += (line.empty() ? "" : " ") + word;
        word.clear();
    }

    flush();
    return lines;
}

}

// ---------------------------------------------------------------- inicio

void Game::start(const Level* level, const ControlLabels& labels, bool withTutorial) {
    *this = Game{};
    level_ = level;
    labels_ = labels;
    position_ = level->spawn;
    yaw_ = level->spawnYaw;
    fov_ = BASE_FOV;

    for (const WeaponType& w : level->weapons)
        ammo_.push_back(w.magazine);

    // Las particulas usan la fuente del material "blood", si existe.
    int m = level->findMaterial("blood");
    particleTag_ = m >= 0 ? level->materials[m].surface.tag : 0;

    tutorialActive_ = withTutorial && level->hasTutorial;
    wave_ = tutorialActive_ ? 0 : 1;

    poseWeapon(0.0f);

    // Mapa de navegacion de los enemigos: se construye una vez por partida.
    float widest = ENEMY_RADIUS, tallest = ENEMY_HEIGHT;

    for (const EnemyType& t : level->enemyTypes) {
        widest = std::max(widest, t.radius);
        tallest = std::min(tallest, t.height);
    }

    nav_.build(level->solids, widest + 0.08f, 1.15f, tallest);

    if (tutorialActive_) {
        beginStep();
    } else {
        spawnWave();
        showBanner("OLEADA 1", 2.0f);
    }
}

void Game::sound(Sfx id, const Vector3& at, float volume, float pitch) {
    if (sounds_.size() >= 64)
        return;

    SoundEvent e;
    e.id = id;
    e.position = at;
    e.volume = volume;
    e.pitch = pitch;
    e.positional = true;
    sounds_.push_back(e);
}

void Game::sound2d(Sfx id, float volume, float pitch) {
    if (sounds_.size() >= 64)
        return;

    SoundEvent e;
    e.id = id;
    e.volume = volume;
    e.pitch = pitch;
    sounds_.push_back(e);
}

void Game::takeSounds(std::vector<SoundEvent>& out) {
    out.insert(out.end(), sounds_.begin(), sounds_.end());
    sounds_.clear();
}

float Game::musicIntensity() const {
    if (!level_ || health_ <= 0)
        return 0.0f;

    if (tutorialActive_)
        return 0.3f + 0.1f * (stepDone_ >= 0 ? 1.0f : 0.0f);

    if (enemies_.empty())
        return 0.3f;

    // Pelea: sube con el estilo, asi la melodia entra cuando juegas bien.
    return std::min(1.0f, 0.6f + style_ / 220.0f);
}

float Game::randomUnit() {
    random_ ^= random_ << 13;
    random_ ^= random_ >> 17;
    random_ ^= random_ << 5;
    return static_cast<float>(random_ & 0xFFFFFF) / 16777215.0f;
}

Vector3 Game::forward() const {
    return {-std::sin(yaw_) * std::cos(pitch_),
            std::sin(pitch_),
            -std::cos(yaw_) * std::cos(pitch_)};
}

Vector3 Game::eyePosition() const {
    return position_ + Vector3(0, eyeY_, 0);
}

Matrix4 Game::cameraRotation() const {
    return Matrix4::rotationY(yaw_) * Matrix4::rotationX(pitch_ + kickPitch_) *
           Matrix4::rotationZ(roll_);
}

// Donde se dibuja el arma (espacio de camara), con balanceo.
Matrix4 Game::weaponBase() const {
    return Matrix4::translation({0.38f + swayX_, -0.37f + swayY_ - landDip_ * 0.5f, -0.88f}) *
           Matrix4::rotationY(0.12f);
}

Vector3 Game::muzzleView() const {
    const WeaponType& w = level_->weapons[weapon_];
    Matrix4 m = weaponBase();

    if (!weaponAnim_.mats.empty())
        m = m * weaponAnim_.mats[0];

    return m.transformPoint(w.muzzle);
}

void Game::showBanner(const std::string& text, float seconds) {
    bannerText_ = text;
    banner_ = seconds;
}

std::vector<Vector3> Game::enemyPositions() const {
    std::vector<Vector3> out;

    for (const Enemy& e : enemies_)
        out.push_back(e.position);

    return out;
}

void Game::debugPlace(const Vector3& position, float yaw, float pitch) {
    position_ = position;
    velocity_ = {};
    yaw_ = yaw;
    pitch_ = pitch;
}

// ------------------------------------------------------ efectos y luces

void Game::emit(const Vector3& at, const Vector3& velocity, const Vector3& color,
                float life, float size, float gravity) {
    if (particles_.size() >= 700)
        return;

    particles_.push_back({at, velocity, color, life, size, gravity, particleTag_});
}

void Game::burst(const Vector3& at, const Vector3& color, int count, float speed, float size) {
    for (int i = 0; i < count; ++i) {
        Vector3 v(randomUnit() * 2 - 1, randomUnit() * 1.6f - 0.4f, randomUnit() * 2 - 1);
        emit(at, v * (speed * (0.4f + randomUnit())), color * (0.6f + randomUnit() * 0.5f),
             0.35f + randomUnit() * 0.7f, size * (0.6f + randomUnit()), 16.0f);
    }
}

void Game::dust(const Vector3& at, int count, float speed) {
    for (int i = 0; i < count; ++i) {
        float a = randomUnit() * 2 * PI;
        Vector3 v(std::cos(a) * speed * (0.5f + randomUnit()), 0.6f + randomUnit() * 1.2f,
                  std::sin(a) * speed * (0.5f + randomUnit()));
        float shade = 0.45f + randomUnit() * 0.25f;
        emit(at + Vector3(0, 0.08f, 0), v, {shade * 1.05f, shade * 0.85f, shade * 0.8f},
             0.3f + randomUnit() * 0.35f, 0.09f + randomUnit() * 0.07f, 3.0f);
    }
}

void Game::addLight(const Vector3& at, const Vector3& color, float radius, float life) {
    if (lights_.size() >= 12)
        lights_.erase(lights_.begin());

    lights_.push_back({at, color, radius, life, life});
}

Vector3 Game::dynamicLight(const Vector3& position, const Vector3& normal,
                           const Vector3& albedo) const {
    Vector3 sum;

    for (const DynLight& l : frameLights_) {
        Vector3 d = l.position - position;
        float dist2 = Vector3::dot(d, d);

        if (dist2 >= l.radius * l.radius)
            continue;

        float dist = std::sqrt(dist2);
        float falloff = 1.0f - dist / l.radius;
        float facing = dist > 0.001f ? Vector3::dot(normal, d) / dist : 1.0f;
        float fade = l.maxLife > 0 ? l.life / l.maxLife : 1.0f;

        sum += l.color * (falloff * falloff * std::max(0.12f, facing) * 2.2f * fade);
    }

    return albedo.mul(sum);
}

// ------------------------------------------------------------ animacion

void Game::advance(Animated& a, const Animation& anim, int clip, float clipTime,
                   float dt, float blendTime) {
    Pose pose;
    anim.sample(clip, clipTime, pose);

    if (a.last.empty()) {
        a.prev = pose;
        a.blend = 1.0f;
    } else if (clip != a.clip) {
        a.prev = a.last;
        a.blend = 0.0f;
    }

    a.clip = clip;
    a.blend += dt;

    if (a.blend < blendTime) {
        Pose mixed;
        blendPose(a.prev, pose, a.blend / blendTime, mixed);
        pose = mixed;
    }

    a.last = pose;
    anim.matrices(pose, a.mats);
}

void Game::poseEnemy(Enemy& e, float dt, int clip, float clipTime, float blend) {
    const EnemyType& type = level_->enemyTypes[e.type];
    advance(e.anim, level_->animations[type.rig.anim], clip, clipTime, dt, blend);
}

void Game::poseWeapon(float dt) {
    const WeaponType& w = level_->weapons[weapon_];
    const Animation& anim = level_->animations[w.rig.anim];
    int clip = w.clipIdle;
    float t = time_;
    float blend = 0.12f;

    switch (weaponState_) {
    case WeaponState::SwapOut:
        clip = w.clipSwapOut;
        t = weaponTime_;
        blend = 0.05f;
        break;
    case WeaponState::SwapIn:
        clip = w.clipSwapIn;
        t = weaponTime_;
        blend = 0.0f;
        break;
    case WeaponState::Reloading:
        clip = w.clipReload;
        t = weaponTime_ / w.reload * anim.clipDuration(clip, w.reload);
        blend = 0.1f;
        break;
    case WeaponState::Ready:
        if (w.clipFire >= 0 && fireTime_ < anim.clipDuration(w.clipFire, 0.3f)) {
            clip = w.clipFire;
            t = fireTime_;
            blend = 0.03f;
        } else if (speedFx_ > 0.25f && grounded_ && !sliding_) {
            clip = w.clipWalk;
            t = bob_ / (2.0f * PI) * anim.clipDuration(clip, 0.6f);
        }
        break;
    }

    advance(weaponAnim_, anim, clip, t, dt, blend);
}

// ------------------------------------------------------------- jugador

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
            const float before = p.y - d.y;

            if (d.y <= 0 && before >= b.max.y - 0.02f) {
                p.y = b.max.y;
                ground = true;
            } else if (d.y > 0 && before + height <= b.min.y + 0.02f) {
                p.y = b.min.y - height;
                if (ceiling) *ceiling = true;
            } else {
                // Ya estaba metido de lado (empujon, esquina): se saca por el
                // lado mas cercano en vez de teletransportarlo encima de la caja.
                p.y = before;
                const float left = p.x + radius - b.min.x, rightSide = b.max.x - (p.x - radius);
                const float front = p.z + radius - b.min.z, back = b.max.z - (p.z - radius);
                const float best = std::min(std::min(left, rightSide), std::min(front, back));

                if (best == left) p.x = b.min.x - radius;
                else if (best == rightSide) p.x = b.max.x + radius;
                else if (best == front) p.z = b.min.z - radius;
                else p.z = b.max.z + radius;
            }
        }
    }

    return ground;
}

void Game::movePlayer(const InputState& input, float dt) {
    yaw_ -= input.turn;
    pitch_ = clampf(pitch_ + input.lookUp, -1.4f, 1.4f);
    stats_.lookAngle += std::fabs(input.turn) + std::fabs(input.lookUp);

    Vector3 ahead(-std::sin(yaw_), 0, -std::cos(yaw_));
    Vector3 right(std::cos(yaw_), 0, -std::sin(yaw_));
    Vector3 wish = ahead * input.moveY + right * input.moveX;

    if (wish.length() > 1.0f)
        wish = wish.normalized();

    if (wish.length() > 0.2f)
        stats_.moveTime += dt;

    bool jumpPressed = input.jump && !previous_.jump;
    bool dashPressed = input.dash && !previous_.dash;
    bool slidePressed = input.slide && !previous_.slide;

    stamina_ = std::min(3.0f, stamina_ + dt * 0.7f);

    if (dashPressed && stamina_ >= 1.0f) {
        stamina_ -= 1.0f;
        dashTimer_ = 0.16f;
        dashDirection_ = wish.length() > 0.1f ? wish.normalized() : ahead;
        ++stats_.dashes;
        sound2d(Sfx::Dash);
        addLight(eyePosition() + dashDirection_ * 0.5f, {0.3f, 0.8f, 1.0f}, 7.0f, 0.2f);
        dust(position_, 8, 3.0f);
    }

    if (slidePressed && !grounded_) {
        slamming_ = true;
        sound2d(Sfx::Dash, 0.6f, 0.7f);
    }

    bool wasSliding = sliding_;
    sliding_ = input.slide && grounded_;

    if (sliding_ && !wasSliding) {
        ++stats_.slides;
        sound2d(Sfx::Slide);
    }

    if (dashTimer_ > 0) {
        dashTimer_ -= dt;
        velocity_.x = dashDirection_.x * 26.0f;
        velocity_.z = dashDirection_.z * 26.0f;
        velocity_.y = 0;

        // Estela: lineas de velocidad que se quedan atras.
        for (int i = 0; i < 4; ++i) {
            Vector3 off(randomUnit() * 2 - 1, randomUnit() * 1.4f - 0.3f, randomUnit() * 2 - 1);
            Vector3 at = eyePosition() + dashDirection_ * (1.0f + randomUnit() * 3.0f) + off * 1.1f;

            for (int k = 0; k < 3; ++k)
                emit(at - dashDirection_ * (0.35f * k), dashDirection_ * -4.0f,
                     {0.55f + 0.1f * k, 0.9f, 1.0f}, 0.14f, 0.035f, 0.0f);
        }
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
            ++stats_.jumps;
            dust(position_, 5, 2.5f);
            sound2d(Sfx::Jump);
        } else if (wallTimer_ > 0 && wallJumps_ < 3) {
            velocity_.y = 8.5f;
            velocity_.x = wallNormal_.x * 10.0f;
            velocity_.z = wallNormal_.z * 10.0f;
            wallTimer_ = 0;
            ++wallJumps_;
            ++stats_.wallJumps;
            ++stats_.jumps;
            dust(position_ + Vector3(0, 1.0f, 0) - wallNormal_ * 0.3f, 8, 2.5f);
            sound2d(Sfx::WallJump);
        }
    }

    lastVy_ = velocity_.y;

    bool wasGrounded = grounded_;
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

        if (!wasGrounded && lastVy_ < -5.0f) {
            float impact = std::min(1.0f, -lastVy_ / 20.0f);
            landDip_ = std::max(landDip_, 0.05f + impact * 0.16f);
            dust(position_, 6 + static_cast<int>(impact * 12), 2.0f + impact * 3.0f);
            sound2d(Sfx::Land, 0.5f + impact * 0.6f);
        }

        if (wasSlamming) {
            ++stats_.slams;
            sound(Sfx::Slam, position_);
            shake_ = 0.35f;
            landDip_ = 0.25f;
            addLight(position_ + Vector3(0, 0.5f, 0), {1.0f, 0.6f, 0.2f}, 11.0f, 0.3f);
            burst(position_, {1.0f, 0.75f, 0.2f}, 26, 7.0f, 0.12f);

            // Onda expansiva de polvo.
            for (int i = 0; i < 28; ++i) {
                float a = i * 2 * PI / 28;
                emit(position_ + Vector3(0, 0.1f, 0),
                     {std::cos(a) * 9.0f, 0.4f, std::sin(a) * 9.0f},
                     {1.0f, 0.6f + randomUnit() * 0.2f, 0.25f}, 0.4f, 0.11f, 1.0f);
            }

            for (Enemy& e : enemies_) {
                Vector3 d = e.position - position_;

                if (d.length() < 4.0f) {
                    e.fall = 8.0f;
                    e.health -= 1.0f;
                    e.flash = 0.15f;
                    e.alert = true;
                    e.knock += Vector3(d.x, 0, d.z).normalized() * 6.0f;
                }
            }
        }
    }

    for (const JumpPad& pad : level_->jumpPads) {
        Vector3 d = position_ - pad.position;

        if (std::fabs(d.x) < 1.0f && std::fabs(d.z) < 1.0f && std::fabs(d.y) < 0.4f) {
            velocity_.y = pad.power;
            grounded_ = false;
            ++stats_.pads;
            sound(Sfx::Pad, pad.position);
            addLight(pad.position + Vector3(0, 0.5f, 0), {0.2f, 1.0f, 0.5f}, 8.0f, 0.4f);
            burst(pad.position, {0.3f, 1.0f, 0.6f}, 14, 5.0f, 0.1f);
        }
    }

    if (position_.y < -20.0f) {
        position_ = level_->spawn;
        velocity_ = {};
        health_ -= 25;
    }

    float hspeed = std::sqrt(velocity_.x * velocity_.x + velocity_.z * velocity_.z);
    speedFx_ = hspeed / 9.0f;

    if (grounded_ && hspeed > 2.0f && !sliding_) {
        bob_ += hspeed * dt * 1.25f;
        stepDistance_ += hspeed * dt;

        if (stepDistance_ >= 2.1f) {
            stepDistance_ -= 2.1f;
            dust(position_, 2, 1.2f);
            stepSide_ = 1.0f - stepSide_;
            sound2d(Sfx::Step, 0.55f, 0.92f + stepSide_ * 0.16f + randomUnit() * 0.06f);
        }
    }

    if (sliding_ && hspeed > 3.0f) {
        // Chispas y polvo bajo el cuerpo al deslizar.
        Vector3 back = Vector3(velocity_.x, 0, velocity_.z).normalized() * -1.0f;

        for (int i = 0; i < 2; ++i)
            emit(position_ + Vector3(0, 0.05f, 0) + back * 0.3f,
                 back * (2.0f + randomUnit() * 2.0f) + Vector3(randomUnit() - 0.5f, 1.0f + randomUnit() * 1.5f, randomUnit() - 0.5f),
                 {1.0f, 0.65f + randomUnit() * 0.2f, 0.25f}, 0.25f, 0.05f, 12.0f);

        if (randomUnit() < dt * 14.0f)
            dust(position_, 1, 1.5f);
    }
}

// --------------------------------------------------------------- arma

void Game::startReload() {
    weaponState_ = WeaponState::Reloading;
    weaponTime_ = 0;
    ejected_ = false;
}

void Game::fire() {
    const WeaponType& w = level_->weapons[weapon_];
    --ammo_[weapon_];
    ++stats_.shots;
    cooldown_ = w.cooldown;
    fireTime_ = 0;
    muzzle_ = MUZZLE_TIME;
    sound2d(w.pellets > 1 ? Sfx::Shotgun : Sfx::Revolver, 1.0f, 0.97f + randomUnit() * 0.06f);
    kickPitch_ += w.pellets > 1 ? 0.075f : 0.035f;
    shake_ = std::max(shake_, w.pellets > 1 ? 0.14f : 0.07f);

    const Vector3 origin = eyePosition();
    const Vector3 aim = forward();
    const Vector3 right = Vector3::cross(aim, {0, 1, 0}).normalized();
    const Vector3 up = Vector3::cross(right, aim);
    const Matrix4 camera = cameraRotation();
    const Vector3 muzzle = origin + camera.transformPoint(muzzleView());

    // Fogonazo: luz, chispas y humo.
    addLight(muzzle + aim * 1.4f, {1.0f, 0.72f, 0.32f}, w.pellets > 1 ? 11.0f : 8.0f, 0.09f);

    for (int i = 0; i < (w.pellets > 1 ? 14 : 7); ++i) {
        Vector3 v = aim * (7.0f + randomUnit() * 9.0f) +
                    right * ((randomUnit() - 0.5f) * 4.0f) + up * ((randomUnit() - 0.5f) * 4.0f);
        emit(muzzle, v, {1.0f, 0.75f + randomUnit() * 0.25f, 0.3f}, 0.12f + randomUnit() * 0.12f,
             0.035f + randomUnit() * 0.025f, 4.0f);
    }

    for (int i = 0; i < 3; ++i)
        emit(muzzle + aim * 0.1f, aim * (1.5f + randomUnit()) + up * (0.6f + randomUnit()),
             {0.5f, 0.48f, 0.46f}, 0.5f + randomUnit() * 0.4f, 0.1f + randomUnit() * 0.06f, -1.2f);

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

            const EnemyType& et = level_->enemyTypes[e.type];
            Box b{e.position - Vector3(et.radius, 0, et.radius),
                  e.position + Vector3(et.radius, et.height, et.radius)};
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
            victim->alert = true;
            victim->knock += Vector3(dir.x, 0, dir.z) * (w.pellets > 1 ? 0.7f : 1.6f);
            if (hitMarker_ <= 0.0f) {
                sound2d(Sfx::HitMarker, 0.7f);
                sound(Sfx::Hit, hit, 0.9f, 0.9f + randomUnit() * 0.25f);
            }

            hitMarker_ = 0.14f;
            burst(hit, {1.0f, 0.04f, 0.02f}, 6, 4.0f, 0.1f);

            if (pellet == 0)
                addLight(hit - dir * 0.3f, {1.0f, 0.15f, 0.08f}, 4.5f, 0.12f);
        } else if (distance < 80.0f) {
            burst(hit - dir * 0.1f, {1.0f, 0.8f, 0.3f}, 4, 2.5f, 0.05f);

            if (pellet == 0)
                addLight(hit - dir * 0.3f, {1.0f, 0.6f, 0.2f}, 4.0f, 0.1f);
        }

        // Estela del disparo.
        for (float t = 1.5f; t < distance && particles_.size() < 700; t += 1.4f) {
            emit(muzzle + dir * t - up * (0.2f / (1.0f + t)), {}, {1.0f, 0.9f, 0.4f}, 0.05f,
                 0.04f, 0.0f);

            if (w.pellets > 1)
                break;
        }
    }
}

void Game::updateWeapon(const InputState& input, float dt) {
    const int count = static_cast<int>(level_->weapons.size());
    const WeaponType& w = level_->weapons[weapon_];
    const Animation& anim = level_->animations[w.rig.anim];

    cooldown_ = std::max(0.0f, cooldown_ - dt);
    fireTime_ += dt;
    muzzle_ = std::max(0.0f, muzzle_ - dt);
    hitMarker_ = std::max(0.0f, hitMarker_ - dt);

    bool swapPressed = input.swap && !previous_.swap;
    bool reloadPressed = input.reload && !previous_.reload;

    if (swapPressed && count > 1 &&
        (weaponState_ == WeaponState::Ready || weaponState_ == WeaponState::Reloading)) {
        pendingWeapon_ = (weapon_ + 1) % count;
        weaponState_ = WeaponState::SwapOut;
        weaponTime_ = 0;
        sound2d(Sfx::SwapOut);
    }

    switch (weaponState_) {
    case WeaponState::Ready:
        if (reloadPressed && ammo_[weapon_] < w.magazine) {
            startReload();
        } else if (input.fire && cooldown_ <= 0) {
            if (ammo_[weapon_] > 0) {
                fire();
            } else {
                sound2d(Sfx::Empty);
                startReload();
            }
        }
        break;

    case WeaponState::Reloading: {
        weaponTime_ += dt;

        if (weaponTime_ - dt < w.reload * 0.62f && weaponTime_ >= w.reload * 0.62f)
            sound2d(Sfx::ReloadLoad);

        if (!ejected_ && weaponTime_ >= w.reload * 0.33f) {
            ejected_ = true;
            sound2d(Sfx::ReloadEject);
            int spent = std::max(1, std::min(8, w.magazine - ammo_[weapon_]));
            bool shell = w.pellets > 1;
            Matrix4 camera = cameraRotation();
            Vector3 from = eyePosition() + camera.transformPoint(
                               weaponBase().transformPoint({-0.03f, -0.02f, -0.08f}));

            for (int i = 0; i < spent; ++i) {
                Vector3 v = camera.transformPoint({-1.0f - randomUnit() * 1.2f, -0.5f + randomUnit(),
                                                   0.5f + randomUnit()});
                emit(from, v, shell ? Vector3(0.95f, 0.15f, 0.1f) : Vector3(1.0f, 0.82f, 0.3f),
                     1.1f, shell ? 0.07f : 0.045f, 14.0f);
            }
        }

        if (weaponTime_ >= w.reload) {
            ammo_[weapon_] = w.magazine;
            weaponState_ = WeaponState::Ready;
            sound2d(Sfx::ReloadClose);
            ++stats_.reloads;
            cooldown_ = 0.08f;
            addLight(eyePosition() + cameraRotation().transformPoint(muzzleView()),
                     {0.3f, 0.8f, 1.0f}, 3.0f, 0.12f);
        }
        break;
    }

    case WeaponState::SwapOut:
        weaponTime_ += dt;

        if (weaponTime_ >= anim.clipDuration(w.clipSwapOut, 0.2f)) {
            weapon_ = pendingWeapon_;
            weaponState_ = WeaponState::SwapIn;
            weaponTime_ = 0;
            sound2d(Sfx::SwapIn);
            ++stats_.swaps;
            kickPitch_ += 0.01f;
        }
        break;

    case WeaponState::SwapIn: {
        weaponTime_ += dt;
        const WeaponType& now = level_->weapons[weapon_];

        if (weaponTime_ >= level_->animations[now.rig.anim].clipDuration(now.clipSwapIn, 0.3f))
            weaponState_ = WeaponState::Ready;
        break;
    }
    }
}

// -------------------------------------------------------------- camara

void Game::updateCamera(const InputState& input, float dt) {
    const Vector3 right(std::cos(yaw_), 0, -std::sin(yaw_));
    const float k = std::min(1.0f, dt * 14.0f);

    eyeY_ += ((sliding_ ? 0.8f : 1.55f) - eyeY_) * k;
    landDip_ *= std::exp(-dt * 7.0f);
    kickPitch_ *= std::exp(-dt * 9.0f);

    if (landDip_ < 0.002f)
        landDip_ = 0;

    float strafe = Vector3::dot(velocity_, right);
    float targetRoll = -clampf(strafe * 0.004f, -0.05f, 0.05f);

    if (sliding_)
        targetRoll -= 0.05f;

    if (dashTimer_ > 0)
        targetRoll -= clampf(Vector3::dot(dashDirection_, right) * 0.08f, -0.08f, 0.08f);

    roll_ += (targetRoll - roll_) * std::min(1.0f, dt * 9.0f);

    float targetFov = BASE_FOV + (dashTimer_ > 0 ? 0.3f : 0.0f) + (sliding_ ? 0.1f : 0.0f) +
                      clampf(speedFx_ - 1.0f, 0.0f, 1.0f) * 0.05f;
    fov_ += (targetFov - fov_) * std::min(1.0f, dt * 10.0f);

    // El arma se queda un poco atras al girar y al moverse de lado.
    float rate = dt > 0.0001f ? 1.0f / dt : 0.0f;
    float targetX = clampf(-input.turn * rate * 0.012f - strafe * 0.003f, -0.07f, 0.07f);
    float targetY = clampf(input.lookUp * rate * 0.012f, -0.05f, 0.05f);
    swayX_ += (targetX - swayX_) * std::min(1.0f, dt * 10.0f);
    swayY_ += (targetY - swayY_) * std::min(1.0f, dt * 10.0f);
}

// ------------------------------------------------------------ enemigos

void Game::spawnEnemy(int type, const Vector3& at, bool alert) {
    Enemy e;
    e.type = type;
    e.position = at;
    e.health = level_->enemyTypes[type].health;
    e.alert = alert;
    e.idleDelay = 0.7f + randomUnit() * 0.8f;
    e.yaw = std::atan2(-(position_.x - at.x), -(position_.z - at.z));

    const EnemyType& t = level_->enemyTypes[type];
    poseEnemy(e, 0.0f, t.clipIdle, 0.0f);
    enemies_.push_back(e);

    addLight(at + Vector3(0, 1.0f, 0), {1.0f, 0.2f, 0.1f}, 6.0f, 0.4f);
    sound(Sfx::Spawn, at, 0.9f);
    burst(at + Vector3(0, 0.2f, 0), {1.0f, 0.3f, 0.1f}, 10, 3.0f, 0.1f);
    dust(at, 8, 2.5f);
}

int Game::debugSpawn(const std::string& type, const Vector3& position, bool alert) {
    int t = level_ ? level_->findEnemyType(type) : -1;

    if (t < 0)
        return -1;

    spawnEnemy(t, position, alert);
    return static_cast<int>(enemies_.size()) - 1;
}

bool Game::debugPose(int enemy, const std::string& clip, float time) {
    if (enemy < 0 || enemy >= static_cast<int>(enemies_.size()))
        return false;

    Enemy& e = enemies_[enemy];
    const Animation& anim = level_->animations[level_->enemyTypes[e.type].rig.anim];
    int c = anim.findClip(clip);

    if (c < 0)
        return false;

    e.anim.mats.clear();
    e.anim.last = Pose();
    poseEnemy(e, 0.0f, c, time, 0.0f);
    return true;
}

int Game::debugEnemyState(int enemy) const {
    if (enemy < 0 || enemy >= static_cast<int>(enemies_.size()))
        return -1;

    return static_cast<int>(enemies_[enemy].state);
}

void Game::spawnWave() {
    int copies = std::min(3, 1 + (std::max(1, wave_) - 1) / 2);

    for (int c = 0; c < copies; ++c)
        for (const EnemySpawn& s : level_->enemies)
            spawnEnemy(s.type, s.position + Vector3(c * 1.2f, 0, c * 0.9f), wave_ > 1);
}

void Game::updateEnemies(float dt) {
    nav_.update(position_, dt);

    for (size_t i = 0; i < enemies_.size(); ++i) {
        Enemy& e = enemies_[i];
        const EnemyType& type = level_->enemyTypes[e.type];
        const Animation& anim = level_->animations[type.rig.anim];

        e.flash = std::max(0.0f, e.flash - dt);
        e.cooldown = std::max(0.0f, e.cooldown - dt);

        Vector3 to = position_ - e.position;
        Vector3 flat(to.x, 0, to.z);
        float distance = flat.length();
        Vector3 aim = distance > 0.001f ? flat * (1.0f / distance) : Vector3(0, 0, -1);
        Vector3 move;
        Vector3 face = aim;          // hacia donde mira
        float turnRate = 8.0f;
        bool crashed = false;

        switch (e.state) {
        case EnemyState::Idle:
            e.stateTime += dt;
            turnRate = 0.0f;

            if (e.stateTime >= e.idleDelay && (e.alert || distance < type.sight)) {
                e.state = EnemyState::Chase;
                e.stateTime = 0;
                e.alert = true;
            }
            break;

        case EnemyState::Chase: {
            const bool close = distance <= (type.charger ? 2.0f : type.range * 0.85f);
            const bool inSight = nav_.clear(e.position, position_);

            if (!close) {
                // Sigue la ruta del mapa de navegacion en vez de ir en linea recta.
                Vector3 dir = nav_.steer(e.position);

                // Anti-atasco: si apenas avanza, rodea hacia un lado un momento.
                if (e.detour > 0) {
                    e.detour -= dt;
                    dir = (dir + e.dir * 1.3f).normalized();
                }

                move = dir * type.speed;
                if (!inSight)
                    face = dir;
            }

            if (inSight && e.cooldown <= 0 && std::fabs(to.y) < 1.8f) {
                if (type.charger && distance < type.trigger) {
                    e.state = EnemyState::Windup;
                    e.stateTime = 0;
                    e.hitDone = false;
                    e.dir = aim;
                    sound(Sfx::EnemyWindup, e.position);
                } else if (!type.charger && distance < type.range) {
                    e.state = EnemyState::Attack;
                    e.stateTime = 0;
                    e.hitDone = false;
                    sound(Sfx::EnemyAttack, e.position);
                }
            }
            break;
        }

        case EnemyState::Windup: {
            // Se agacha y apunta, como un corredor en la linea de salida.
            e.stateTime += dt;
            const float duration = anim.clipDuration(type.clipWindup, 0.7f);
            const float lockAt = duration - 0.25f;
            turnRate = e.stateTime < lockAt ? 7.0f : 0.0f;

            if (!e.hitDone && e.stateTime >= lockAt) {
                // Aqui se fija la direccion: esquivar de lado funciona.
                e.hitDone = true;
                e.dir = aim;
                e.chargeLeft = clampf(distance + 3.5f, 6.0f, 13.0f);
                face = aim;
                e.yaw = std::atan2(-aim.x, -aim.z);
                sound(Sfx::EnemyCharge, e.position);
            }

            // Polvo bajo las patas mientras rasca el suelo.
            if (randomUnit() < dt * 14.0f)
                dust(e.position + Vector3(0, 0.05f, 0) + aim * (-0.3f), 1, 1.6f);

            if (e.stateTime >= duration) {
                e.state = EnemyState::Charge;
                e.stateTime = 0;
                e.hitDone = false;
            }
            break;
        }

        case EnemyState::Charge: {
            e.stateTime += dt;
            const float speed = type.chargeSpeed * std::min(1.0f, 0.45f + e.stateTime / 0.14f);
            move = e.dir * speed;
            e.chargeLeft -= speed * dt;
            turnRate = 0.0f;
            e.yaw = std::atan2(-e.dir.x, -e.dir.z);

            if (randomUnit() < dt * 40.0f)
                dust(e.position + Vector3(0, 0.05f, 0) - e.dir * 0.5f, 1, 2.0f);

            // La punta de las puas es la lanza: golpea un poco por delante.
            const Vector3 tip = e.position + e.dir * 0.8f;
            Vector3 gap(position_.x - tip.x, 0, position_.z - tip.z);

            if (!e.hitDone && gap.length() < 1.2f && std::fabs(to.y) < 1.9f) {
                e.hitDone = true;

                if (dashTimer_ > 0) {
                    // Esquivada perfecta con el dash.
                    style_ = std::min(400.0f, style_ + 45.0f);
                    sound(Sfx::Dodge, position_);
                } else {
                    health_ -= type.damage * (tutorialActive_ ? 0.35f : 1.0f);
                    hurt_ = 0.4f;
                    shake_ = 0.4f;
                    style_ *= 0.5f;
                    velocity_.x += e.dir.x * 12.0f;
                    velocity_.z += e.dir.z * 12.0f;
                    velocity_.y = std::max(velocity_.y, 4.0f);
                    addLight(position_ + Vector3(0, 1.0f, 0), {1.0f, 0.1f, 0.05f}, 6.0f, 0.2f);
                    burst(position_ + Vector3(0, 1.0f, 0), {0.95f, 0.02f, 0.02f}, 18, 4.0f, 0.12f);
                    sound(Sfx::PlayerHurt, position_);
                    e.state = EnemyState::Recover;
                    e.stateTime = 0;
                    e.hitDone = false;
                    e.cooldown = 0.8f;
                    break;
                }
            }

            if (e.chargeLeft <= 0 || e.stateTime > type.chargeTime + 0.2f) {
                e.state = EnemyState::Recover;
                e.stateTime = 0;
                e.hitDone = false;
            }
            break;
        }

        case EnemyState::Recover: {
            // Frena derrapando; si se estrello contra una pared queda aturdido mas rato.
            e.stateTime += dt;
            const float duration = anim.clipDuration(type.clipRecover, 0.8f) * (e.hitDone ? 1.7f : 1.0f);
            turnRate = 0.0f;
            move = e.dir * (e.hitDone ? 0.0f : type.chargeSpeed * 0.55f * std::exp(-e.stateTime * 6.0f));

            if (e.stateTime >= duration) {
                e.state = EnemyState::Chase;
                e.stateTime = 0;
                e.hitDone = false;
                e.cooldown = 0.5f + randomUnit() * 0.7f;
            }
            break;
        }

        case EnemyState::Attack: {
            e.stateTime += dt;
            float duration = anim.clipDuration(type.clipAttack, 0.7f);
            float phase = e.stateTime / duration;
            turnRate = phase < type.hit ? 5.0f : 0.0f;

            if (phase < type.hit && distance > type.range * 0.7f && distance > 0.001f)
                move = aim * (type.speed * 0.35f);

            if (!e.hitDone && phase >= type.hit) {
                e.hitDone = true;

                if (distance < type.range + 0.5f && std::fabs(to.y) < 1.9f && dashTimer_ <= 0) {
                    health_ -= type.damage * (tutorialActive_ ? 0.35f : 1.0f);
                    hurt_ = 0.35f;
                    shake_ = 0.3f;
                    style_ *= 0.5f;
                    velocity_.x += aim.x * 7.0f;
                    velocity_.z += aim.z * 7.0f;
                    addLight(position_ + Vector3(0, 1.0f, 0), {1.0f, 0.1f, 0.05f}, 6.0f, 0.2f);
                    sound(Sfx::PlayerHurt, position_);
                } else {
                    dust(e.position + aim * type.range, 6, 2.5f);
                    sound(Sfx::Slam, e.position + aim * type.range);
                }
            }

            if (e.stateTime >= duration) {
                e.state = EnemyState::Chase;
                e.stateTime = 0;
                e.cooldown = 0.6f + randomUnit() * 0.6f;
            }
            break;
        }
        }

        if (turnRate > 0 && face.length() > 0.001f) {
            float target = std::atan2(-face.x, -face.z);
            float diff = std::remainder(target - e.yaw, 2 * PI);
            e.yaw += diff * std::min(1.0f, dt * turnRate);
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

        move += e.knock;
        e.knock = e.knock * std::exp(-dt * 6.0f);

        e.fall -= 23.0f * dt;
        Vector3 wall;
        const Vector3 before = e.position;
        bool ground = moveBox(e.position, Vector3(move.x, e.fall, move.z) * dt,
                              type.radius, type.height, &wall, nullptr);
        const float moved = Vector3(e.position.x - before.x, 0, e.position.z - before.z).length();
        const bool charging = e.state == EnemyState::Charge;

        // Salta escalones bajos al toparse con ellos (no durante la embestida).
        if (ground)
            e.fall = (wall.length() > 0 && !charging) ? 7.5f : 0.0f;

        // Estrellarse contra una pared en plena embestida.
        if (charging && wall.length() > 0 && e.stateTime > 0.08f &&
            moved < type.chargeSpeed * dt * 0.4f) {
            crashed = true;
            e.state = EnemyState::Recover;
            e.stateTime = 0;
            e.hitDone = true;       // en Recover: "aturdido"
            e.cooldown = 1.0f;
            e.flash = 0.2f;
            burst(e.position + e.dir * 0.8f + Vector3(0, 0.9f, 0), {1.0f, 0.8f, 0.4f}, 24, 5.0f, 0.1f);
            dust(e.position + e.dir * 0.8f, 10, 3.5f);
            addLight(e.position + e.dir * 1.0f + Vector3(0, 1.0f, 0), {1.0f, 0.7f, 0.3f}, 7.0f, 0.25f);
            sound(Sfx::Crash, e.position);

            if ((position_ - e.position).length() < 14.0f)
                shake_ = std::max(shake_, 0.3f);
        }

        // Anti-atasco al perseguir.
        if (e.state == EnemyState::Chase && move.length() > 0.5f) {
            if (moved < type.speed * dt * 0.25f)
                e.stuck += dt;
            else
                e.stuck = std::max(0.0f, e.stuck - dt * 2.0f);

            if (e.stuck > 0.5f) {
                e.stuck = 0;
                e.detour = 0.8f;
                Vector3 side(-aim.z, 0, aim.x);
                e.dir = side * (randomUnit() < 0.5f ? -1.0f : 1.0f);
            }
        } else {
            e.stuck = 0;
        }

        if (e.position.y < -20.0f)
            e.health = 0;

        // Animacion segun lo que esta haciendo.
        const float horizontal = Vector3(move.x, 0, move.z).length();
        bool moving = horizontal > 0.6f;
        int clip = type.clipIdle;
        float clipTime = time_ + e.idleDelay * 3.0f;
        float blend = 0.16f;

        switch (e.state) {
        case EnemyState::Attack:
            clip = type.clipAttack;
            clipTime = e.stateTime;
            break;
        case EnemyState::Windup:
            clip = type.clipWindup;
            clipTime = e.stateTime;
            blend = 0.12f;
            break;
        case EnemyState::Charge:
            clip = type.clipCharge;
            clipTime = e.stateTime;
            blend = 0.05f;
            break;
        case EnemyState::Recover:
            clip = type.clipRecover;
            clipTime = e.stateTime;
            blend = crashed ? 0.02f : 0.08f;
            break;
        default:
            if (moving && e.state == EnemyState::Chase) {
                clip = type.clipWalk;
                e.walkTime += dt * clampf(horizontal / std::max(0.1f, type.speed), 0.4f, 1.6f);
                clipTime = e.walkTime;
            }
            break;
        }

        // Pasos pesados: un golpe sordo cada vez que apoya un pie.
        if (moving && e.state == EnemyState::Chase) {
            const float cycle = anim.clipDuration(type.clipWalk, 0.6f);
            const float before = std::fmod(e.walkTime - dt, cycle * 0.5f);
            const float after = std::fmod(e.walkTime, cycle * 0.5f);

            if (after < before && (position_ - e.position).length() < 18.0f)
                sound(type.charger ? Sfx::StepLight : Sfx::StepHeavy, e.position);
        }

        poseEnemy(e, dt, clip, clipTime, blend);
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
        addLight(center, {1.0f, 0.25f, 0.1f}, 8.0f, 0.35f);
        ++stats_.kills;
        sound(Sfx::Kill, center);
        style_ = std::min(400.0f, style_ + type.score * (grounded_ ? 1.0f : 1.6f));

        // La sangre cura: premio por pelear de cerca.
        if ((position_ - e.position).length() < 6.0f)
            health_ = std::min(100.0f, health_ + 15.0f);

        enemies_.erase(enemies_.begin() + i);
    }
}

void Game::updateEffects(float dt) {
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

    for (size_t i = 0; i < lights_.size();) {
        lights_[i].life -= dt;

        if (lights_[i].life <= 0)
            lights_.erase(lights_.begin() + i);
        else
            ++i;
    }

    // Luces de este cuadro: las transitorias y las llamas parpadeantes.
    frameLights_ = lights_;

    for (const Flame& f : level_->flames) {
        float phase = f.position.x * 1.7f + f.position.z * 0.9f;
        float flicker = 0.72f + 0.2f * std::sin(time_ * f.speed + phase) +
                        0.12f * std::sin(time_ * f.speed * 2.7f + phase * 2.3f);
        frameLights_.push_back({f.position, f.color * flicker, f.radius * (0.9f + 0.1f * flicker),
                                1.0f, 1.0f});
    }
}

// ------------------------------------------------------------ tutorial

int Game::tutorialSteps() const {
    return level_ ? static_cast<int>(level_->tutorial.steps.size()) : 0;
}

float Game::stepProgress(const TutorialStep& s) const {
    float have = 0;

    switch (s.goal) {
    case GoalKind::Wait:     have = stepTime_; break;
    case GoalKind::Move:     have = stats_.moveTime - stepStart_.moveTime; break;
    case GoalKind::Look:     have = stats_.lookAngle - stepStart_.lookAngle; break;
    case GoalKind::Jump:     have = static_cast<float>(stats_.jumps - stepStart_.jumps); break;
    case GoalKind::Dash:     have = static_cast<float>(stats_.dashes - stepStart_.dashes); break;
    case GoalKind::Slide:    have = static_cast<float>(stats_.slides - stepStart_.slides); break;
    case GoalKind::Slam:     have = static_cast<float>(stats_.slams - stepStart_.slams); break;
    case GoalKind::WallJump: have = static_cast<float>(stats_.wallJumps - stepStart_.wallJumps); break;
    case GoalKind::Pad:      have = static_cast<float>(stats_.pads - stepStart_.pads); break;
    case GoalKind::Fire:     have = static_cast<float>(stats_.shots - stepStart_.shots); break;
    case GoalKind::Reload:   have = static_cast<float>(stats_.reloads - stepStart_.reloads); break;
    case GoalKind::Swap:     have = static_cast<float>(stats_.swaps - stepStart_.swaps); break;
    case GoalKind::Kill:     have = static_cast<float>(stats_.kills - stepStart_.kills); break;
    }

    return clampf(have / std::max(0.001f, s.amount), 0.0f, 1.0f);
}

float Game::tutorialProgress() const {
    if (!tutorialActive_)
        return 1.0f;

    return stepDone_ >= 0 ? 1.0f : stepProgress(level_->tutorial.steps[tutorialStep_]);
}

ActionId Game::tutorialHighlight() const {
    if (!tutorialActive_ || stepDone_ >= 0)
        return ActionId::None;

    return level_->tutorial.steps[tutorialStep_].highlight;
}

void Game::beginStep() {
    const TutorialStep& s = level_->tutorial.steps[tutorialStep_];

    stepStart_ = stats_;
    stepTime_ = 0;
    stepDone_ = -1;
    stepSpawned_ = static_cast<int>(s.spawns.size());

    if (s.heal)
        health_ = 100;

    if (s.refill || s.goal == GoalKind::Fire)
        for (size_t i = 0; i < ammo_.size(); ++i)
            ammo_[i] = level_->weapons[i].magazine;

    // Para practicar la recarga el cargador no puede estar lleno.
    if (s.goal == GoalKind::Reload)
        ammo_[weapon_] = std::min(ammo_[weapon_], std::max(0, level_->weapons[weapon_].magazine / 3));

    if (!s.weapon.empty()) {
        int w = level_->findWeapon(s.weapon);

        if (w >= 0 && w != weapon_ && weaponState_ != WeaponState::SwapOut) {
            pendingWeapon_ = w;
            weaponState_ = WeaponState::SwapOut;
            weaponTime_ = 0;
        }
    }

    for (const TutorialSpawn& sp : s.spawns) {
        Vector3 at = sp.position;
        Vector3 d = at - position_;

        // Si aparecen encima del jugador, se espejan al otro lado de la arena.
        if (Vector3(d.x, 0, d.z).length() < 8.0f)
            at = Vector3(-at.x, at.y, -at.z);

        int type = level_->findEnemyType(sp.type);

        if (type >= 0)
            spawnEnemy(type, at, true);
    }
}

void Game::finishTutorial() {
    tutorialActive_ = false;
    enemies_.clear();
    health_ = 100;
    stamina_ = 3;
    waveTimer_ = 0;
    wave_ = 0;

    for (size_t i = 0; i < ammo_.size(); ++i)
        ammo_[i] = level_->weapons[i].magazine;

    sound2d(Sfx::Wave, 0.9f);
    showBanner("TUTORIAL COMPLETO", 3.0f);
}

void Game::skipTutorial() {
    if (tutorialActive_)
        finishTutorial();
}

void Game::updateTutorial(float dt) {
    if (!tutorialActive_)
        return;

    const TutorialStep& s = level_->tutorial.steps[tutorialStep_];
    stepTime_ += dt;

    if (stepDone_ < 0) {
        if (stepProgress(s) >= 1.0f && stepTime_ >= 1.2f) {
            stepDone_ = 0;
            sound2d(Sfx::Ding);
            addLight(eyePosition() + forward() * 0.6f, {0.3f, 1.0f, 0.5f}, 4.0f, 0.25f);

            for (int i = 0; i < 10; ++i)
                emit(eyePosition() + forward() * (1.2f + randomUnit()) +
                         Vector3(randomUnit() - 0.5f, randomUnit() - 0.3f, randomUnit() - 0.5f),
                     {0, 1.5f, 0}, {0.4f, 1.0f, 0.55f}, 0.6f, 0.05f, 0.0f);
        }
    } else {
        stepDone_ += dt;

        if (stepDone_ >= 1.3f) {
            ++tutorialStep_;

            if (tutorialStep_ >= static_cast<int>(level_->tutorial.steps.size()))
                finishTutorial();
            else
                beginStep();
        }
    }
}

std::string Game::expand(const std::string& text) const {
    static const struct { const char* token; ActionId id; } table[] = {
        {"{move}", ActionId::Move}, {"{look}", ActionId::Look}, {"{fire}", ActionId::Fire},
        {"{jump}", ActionId::Jump}, {"{dash}", ActionId::Dash}, {"{slide}", ActionId::Slide},
        {"{swap}", ActionId::Swap}, {"{reload}", ActionId::Reload}, {"{skip}", ActionId::None},
    };

    std::string out = text;

    for (const auto& t : table) {
        size_t at;
        std::string token = t.token;

        while ((at = out.find(token)) != std::string::npos)
            out.replace(at, token.size(), labels_.label(t.id));
    }

    return out;
}

// -------------------------------------------------------------- update

void Game::update(const InputState& input, float dt) {
    if (!level_)
        return;

    dt = std::max(0.0f, std::min(dt, 0.05f));
    time_ += dt;
    hurt_ = std::max(0.0f, hurt_ - dt);
    shake_ = std::max(0.0f, shake_ - dt);
    banner_ = std::max(0.0f, banner_ - dt);
    style_ = std::max(0.0f, style_ - dt * 8.0f);

    if (health_ <= 0) {
        updateEffects(dt);

        // Un disparo nuevo (no mantenido) reinicia, sin repetir el tutorial.
        if (input.fire && !previous_.fire && hurt_ <= 0) {
            const Level* level = level_;
            ControlLabels labels = labels_;
            start(level, labels, false);
            return;
        }

        previous_ = input;
        return;
    }

    if (tutorialActive_ && input.skip && !previous_.skip)
        skipTutorial();

    movePlayer(input, dt);
    updateWeapon(input, dt);
    updateEnemies(dt);
    updateCamera(input, dt);
    updateEffects(dt);
    poseWeapon(dt);
    updateTutorial(dt);

    if (tutorialActive_) {
        // En el tutorial no se puede morir y la vida se recupera sola.
        health_ = std::max(health_, 15.0f);
        health_ = std::min(100.0f, health_ + 4.0f * dt);
    }

    if (!tutorialActive_ && enemies_.empty() && !level_->enemies.empty()) {
        waveTimer_ += dt;

        if (waveTimer_ > 2.5f) {
            waveTimer_ = 0;
            ++wave_;
            spawnWave();
            sound2d(Sfx::Wave);
            showBanner("OLEADA " + std::to_string(wave_), 2.0f);
        }
    }

    if (health_ <= 0) {
        health_ = 0;
        hurt_ = 0.8f;

        if (!deathPlayed_) {
            deathPlayed_ = true;
            sound2d(Sfx::Death);
        }
    }

    previous_ = input;
}

// ------------------------------------------------------------- dibujo

void Game::renderWorld(Framebuffer& fb, float aspect) const {
    if (!level_)
        return;

    float jitter = shake_ > 0 ? std::sin(time_ * 90.0f) * shake_ * 0.08f : 0.0f;
    float bobY = std::sin(bob_) * 0.045f;
    float bobX = std::cos(bob_ * 0.5f) * 0.02f;
    float renderPitch = pitch_ + kickPitch_;
    Vector3 right(std::cos(yaw_), 0, -std::sin(yaw_));
    Vector3 eye = position_ + Vector3(0, eyeY_ + bobY + jitter - landDip_, 0) + right * bobX;

    Rasterizer raster;
    raster.fog = level_->fog;
    raster.projection.fy = 1.0f / std::tan(fov_ * 0.5f);
    raster.projection.fx = raster.projection.fy / aspect;

    Matrix4 view = Matrix4::rotationZ(-roll_) * Matrix4::rotationX(-renderPitch) *
                   Matrix4::rotationY(-yaw_) * Matrix4::translation(-eye);
    Matrix4 camera = Matrix4::rotationY(yaw_) * Matrix4::rotationX(renderPitch) *
                     Matrix4::rotationZ(roll_);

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

    // --- Geometria estatica (luz baked + luces dinamicas) ---
    for (const BakedTriangle& t : level_->geometry) {
        const Material& m = level_->materials[t.material];
        RasterVertex v[3];
        int left = 0, rightSide = 0, above = 0, below = 0, behind = 0;

        for (int i = 0; i < 3; ++i) {
            v[i].world = t.p[i];
            v[i].view = view.transformPoint(t.p[i]);

            float z = -v[i].view.z;
            float sx = v[i].view.x * raster.projection.fx;
            float sy = v[i].view.y * raster.projection.fy;
            if (z <= raster.projection.nearPlane) ++behind;
            if (sx < -z) ++left;
            if (sx > z) ++rightSide;
            if (sy > z) ++above;
            if (sy < -z) ++below;
        }

        if (behind == 3 || left == 3 || rightSide == 3 || above == 3 || below == 3)
            continue;

        bool lit = false;

        if (m.emissive <= 0.0f) {
            for (const DynLight& l : frameLights_) {
                float reach = l.radius + t.radius;

                if ((t.center - l.position).length() < reach) {
                    lit = true;
                    break;
                }
            }
        }

        for (int i = 0; i < 3; ++i) {
            v[i].color = t.color[i];

            if (lit)
                v[i].color += dynamicLight(t.p[i], t.normal, m.color.mul(t.tint[i]));
        }

        raster.drawTriangle(fb, v[0], v[1], v[2], m.surface, t.axis);
    }

    // --- Enemigos ---
    for (const Enemy& e : enemies_) {
        if (e.anim.mats.empty())
            continue;

        const EnemyType& type = level_->enemyTypes[e.type];
        const Mesh& mesh = level_->meshes[type.rig.mesh];
        Vector3 center = view.transformPoint(e.position + Vector3(0, 1.0f, 0));

        if (center.z > 2.5f || -center.z > raster.fog.end + 4.0f)
            continue;

        Matrix4 model = Matrix4::translation(e.position) * Matrix4::rotationY(e.yaw);
        std::vector<Matrix4> world(e.anim.mats.size()), viewMats(e.anim.mats.size());

        for (size_t i = 0; i < world.size(); ++i) {
            world[i] = model * e.anim.mats[i];
            viewMats[i] = view * world[i];
        }

        // Aviso rojo parpadeante justo antes del golpe.
        float warn = 0.0f;

        if (e.state == EnemyState::Attack) {
            float duration = level_->animations[type.rig.anim].clipDuration(type.clipAttack, 0.7f);

            if (e.stateTime / duration < type.hit)
                warn = 0.35f + 0.25f * std::sin(time_ * 34.0f);
        }

        for (const Triangle& t : mesh.triangles) {
            const Material& m = level_->materials[t.material];
            int part = type.rig.partMap[t.part];
            RasterVertex v[3];
            Vector3 w[3];

            for (int i = 0; i < 3; ++i) {
                w[i] = world[part].transformPoint(t.p[i]);
                v[i].view = viewMats[part].transformPoint(t.p[i]);
                v[i].world = t.p[i];
            }

            Vector3 n = Vector3::cross(w[1] - w[0], w[2] - w[0]).normalized();

            for (int i = 0; i < 3; ++i) {
                Vector3 albedo = m.color.mul(t.color[i]);
                v[i].color = level_->shade(w[i], n, albedo, m.emissive) +
                             dynamicLight(w[i], n, albedo);

                if (e.flash > 0)
                    v[i].color += Vector3(0.9f, 0.9f, 0.9f);

                if (warn > 0)
                    v[i].color += Vector3(warn, warn * 0.15f, warn * 0.05f);
            }

            raster.drawTriangle(fb, v[0], v[1], v[2], m.surface, 2);
        }
    }

    // --- Particulas ---
    for (const Particle& p : particles_) {
        float fade = std::min(1.0f, p.life * 6.0f);
        raster.drawPoint(fb, view.transformPoint(p.position), p.size, p.color * fade, p.tag);
    }

    // --- Arma en primera persona ---
    if (health_ > 0 && !weaponAnim_.mats.empty()) {
        const WeaponType& weapon = level_->weapons[weapon_];
        const Mesh& mesh = level_->meshes[weapon.rig.mesh];
        const Matrix4 base = weaponBase();
        std::vector<Matrix4> mats(weaponAnim_.mats.size());
        const float flash = muzzle_ / MUZZLE_TIME;

        for (size_t i = 0; i < mats.size(); ++i)
            mats[i] = base * weaponAnim_.mats[i];

        raster.fog.enabled = false;

        // Escalar en espacio de camara no cambia la silueta, pero evita que
        // el arma se hunda en las paredes.
        const float depthScale = 0.3f;

        for (const Triangle& t : mesh.triangles) {
            const Material& m = level_->materials[t.material];
            const Matrix4& pm = mats[weapon.rig.partMap[t.part]];
            RasterVertex v[3];
            Vector3 w[3];

            for (int i = 0; i < 3; ++i) {
                w[i] = pm.transformPoint(t.p[i]);
                v[i].view = w[i] * depthScale;
                v[i].world = t.p[i];
            }

            Vector3 n = Vector3::cross(w[1] - w[0], w[2] - w[0]).normalized();
            float key = std::max(0.0f, Vector3::dot(n, Vector3(-0.4f, 0.7f, 0.6f).normalized()));

            for (int i = 0; i < 3; ++i) {
                Vector3 albedo = m.color.mul(t.color[i]);
                float facingFlash = 0.35f + 0.65f * std::max(0.0f, Vector3::dot(n, Vector3(0, 0, -1)));
                v[i].color = albedo * (0.45f + key * 0.85f + m.emissive + flash * (0.5f + facingFlash));
            }

            raster.drawTriangle(fb, v[0], v[1], v[2], m.surface, 2);
        }

        // Fogonazo: una estrella brillante en la boca del canon.
        if (muzzle_ > 0) {
            Vector3 p = muzzleView() * depthScale;
            float flicker = 0.75f + 0.25f * std::sin(time_ * 160.0f);
            float s = (0.35f + 0.65f * flash) * flicker;
            const float arm = 0.05f * s;

            raster.drawPoint(fb, p, 0.07f * s, {1.0f, 0.97f, 0.8f}, particleTag_);

            for (int i = 0; i < 4; ++i) {
                float dx = (i == 0) - (i == 1);
                float dy = (i == 2) - (i == 3);

                for (int k = 1; k <= 2; ++k)
                    raster.drawPoint(fb, p + Vector3(dx, dy, 0) * (arm * k), 0.03f * s / k,
                                     {1.0f, 0.65f + 0.15f * k, 0.2f}, particleTag_);
            }

            for (int i = 0; i < 4; ++i)
                raster.drawPoint(fb, p + Vector3(i & 1 ? 0.6f : -0.6f, i & 2 ? 0.6f : -0.6f, 0) * arm,
                                 0.025f * s, {1.0f, 0.55f, 0.15f}, particleTag_);
        }
    }
}

void Game::drawTutorial(CellBuffer& cells, const FontLibrary& fonts) const {
    const TutorialStep& step = level_->tutorial.steps[tutorialStep_];
    const int cols = cells.cols;
    const bool done = stepDone_ >= 0;
    const int linesFont = fonts.find("lines") >= 0 ? fonts.find("lines") : 0;

    const int width = std::min(cols - 4, 64);
    const int x0 = (cols - width) / 2;
    const int y0 = 3;

    std::string label = step.highlight == ActionId::None ? "" : labels_.label(step.highlight);
    bool big = !label.empty() && textLength(label) <= 2;
    const int textX = big ? 13 : 3;
    const int textW = std::max(10, width - textX - 2);

    std::vector<std::string> body;

    for (const std::string& line : step.lines)
        for (const std::string& piece : wrap(expand(line), textW))
            body.push_back(piece);

    std::string stats;

    if (!step.enemy.empty()) {
        int t = level_->findEnemyType(step.enemy);

        if (t >= 0) {
            const EnemyType& e = level_->enemyTypes[t];
            char buffer[96];
            std::snprintf(buffer, sizeof(buffer), "VIDA %.0f   VELOCIDAD %.1f   DAÑO %.0f",
                          e.health, e.speed, e.damage);
            stats = buffer;
        }
    }

    int rows = static_cast<int>(body.size()) + (stats.empty() ? 0 : 1) + 6;

    if (big)
        rows = std::max(rows, 10);

    cells.fillRect(x0, y0, width, rows, rgb(14, 8, 12));

    // Marco.
    const Pixel frame = done ? rgb(90, 230, 120) : rgb(230, 120, 50);
    uint16_t horizontal = fonts.glyphFor(linesFont, 0x2550);
    uint16_t vertical = fonts.glyphFor(linesFont, 0x2551);

    if (!horizontal) horizontal = fonts.textGlyph(0, '=');
    if (!vertical) vertical = fonts.textGlyph(0, '|');

    for (int i = 1; i < width - 1; ++i) {
        cells.put(x0 + i, y0, horizontal, frame);
        cells.put(x0 + i, y0 + rows - 1, horizontal, frame);
    }

    for (int j = 1; j < rows - 1; ++j) {
        cells.put(x0, y0 + j, vertical, frame);
        cells.put(x0 + width - 1, y0 + j, vertical, frame);
    }

    const uint32_t corners[4] = {0x250C, 0x2510, 0x2514, 0x2518};
    const int cx[4] = {x0, x0 + width - 1, x0, x0 + width - 1};
    const int cy[4] = {y0, y0, y0 + rows - 1, y0 + rows - 1};

    for (int i = 0; i < 4; ++i) {
        uint16_t g = fonts.glyphFor(linesFont, corners[i]);
        cells.put(cx[i], cy[i], g ? g : fonts.textGlyph(0, '+'), frame);
    }

    // Titulo y numero de paso.
    char counter[24];
    std::snprintf(counter, sizeof(counter), "%d/%d", tutorialStep_ + 1, tutorialSteps());
    cells.print(fonts, 0, x0 + 2, y0 + 1, step.title + (done ? "  ¡LISTO!" : ""),
                done ? rgb(120, 255, 150) : rgb(255, 205, 90));
    cells.print(fonts, 0, x0 + width - 2 - static_cast<int>(std::string(counter).size()), y0 + 1,
                counter, rgb(150, 140, 140));

    // Tecla grande a la izquierda: parpadea mientras falta por hacer.
    if (big) {
        float pulse = done ? 1.0f : 0.65f + 0.35f * std::sin(time_ * 7.0f);
        Pixel c = done ? rgb(90, 230, 120)
                       : rgb(static_cast<int>(255 * pulse), static_cast<int>(210 * pulse),
                             static_cast<int>(70 * pulse));
        cells.printBig(fonts, 0, x0 + 3, y0 + 2, label, c, fonts.textGlyph(0, '#'));
    }

    int y = y0 + 3;

    for (const std::string& line : body)
        cells.print(fonts, 0, x0 + textX, y++, line, rgb(235, 225, 215));

    if (!stats.empty())
        cells.print(fonts, 0, x0 + textX, y++, stats, rgb(255, 110, 90));

    // Barra de progreso.
    const int barX = x0 + textX;
    const int barW = std::max(6, width - textX - 8);
    float p = tutorialProgress();
    int filled = static_cast<int>(p * barW + 0.5f);
    int barY = y0 + rows - 2;

    for (int i = 0; i < barW; ++i) {
        bool on = i < filled;
        cells.put(barX + i, barY, fonts.textGlyph(0, on ? '#' : '.'),
                  on ? (done ? rgb(90, 230, 120) : rgb(255, 150, 50)) : rgb(90, 70, 70));
    }

    char percent[16];
    std::snprintf(percent, sizeof(percent), "%3d%%", static_cast<int>(p * 100 + 0.5f));
    cells.print(fonts, 0, barX + barW + 1, barY, percent, rgb(200, 190, 180));

    // Como omitir.
    std::string hint = expand("{skip}") + " = omitir tutorial";
    cells.print(fonts, 0, (cols - textLength(hint)) / 2, y0 + rows, hint, rgb(150, 135, 135));
}

void Game::renderHud(CellBuffer& cells, const FontLibrary& fonts) const {
    if (!level_ || cells.cols < 20 || cells.rows < 10)
        return;

    const int cols = cells.cols, rows = cells.rows;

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
                // Sobre una imagen (modo graficos) el tinte se ve por su opacidad.
                c.bgAlpha = std::max<uint8_t>(c.bgAlpha, static_cast<uint8_t>(k * 200.0f));
            }
        }
    }

    // Lineas de velocidad en los bordes al hacer dash o ir muy rapido.
    float speedLines = dashTimer_ > 0 ? 1.0f : clampf((speedFx_ - 1.1f) * 2.0f, 0.0f, 0.5f);

    if (speedLines > 0.05f && health_ > 0) {
        int count = static_cast<int>(cols * rows * 0.035f * speedLines);
        uint32_t seed = static_cast<uint32_t>(time_ * 40.0f) * 2654435761u;

        for (int i = 0; i < count; ++i) {
            seed = seed * 1664525u + 1013904223u;
            int x = static_cast<int>((seed >> 8) % cols);
            seed = seed * 1664525u + 1013904223u;
            int y = static_cast<int>((seed >> 8) % rows);
            float dx = (x - cols * 0.5f) / (cols * 0.5f);
            float dy = (y - rows * 0.5f) / (rows * 0.5f);

            if (dx * dx + dy * dy < 0.35f)
                continue;

            char c = std::fabs(dx) > std::fabs(dy) * 1.8f ? '-' : (std::fabs(dy) > std::fabs(dx) * 1.8f ? '|'
                     : ((dx > 0) == (dy > 0) ? '\\' : '/'));
            cells.put(x, y, fonts.textGlyph(0, c), dashTimer_ > 0 ? rgb(170, 240, 255) : rgb(190, 190, 200));
        }
    }

    if (health_ <= 0) {
        const std::string title = "MUERTO";
        cells.fillRect(0, rows / 2 - 6, cols, 12, rgb(20, 0, 0));
        cells.printBig(fonts, 0, cols / 2 - static_cast<int>(title.size()) * 7 / 2,
                       rows / 2 - 5, title, rgb(255, 235, 200), fonts.textGlyph(0, '#'));
        cells.print(fonts, 0, cols / 2 - 12, rows / 2 + 3,
                    "DISPARA PARA VOLVER", rgb(255, 220, 200));
        return;
    }

    // Mira y marca de impacto.
    const int mx = cols / 2, my = rows / 2;
    cells.put(mx, my, fonts.textGlyph(0, '+'), weaponState_ == WeaponState::Reloading ?
                                                   rgb(150, 150, 150) : rgb(255, 255, 255));

    if (muzzle_ > 0)
        cells.put(mx, my, fonts.textGlyph(0, 'X'), rgb(255, 230, 90));

    if (hitMarker_ > 0) {
        Pixel red = rgb(255, 70, 60);
        cells.put(mx - 2, my - 1, fonts.textGlyph(0, '\\'), red);
        cells.put(mx + 2, my - 1, fonts.textGlyph(0, '/'), red);
        cells.put(mx - 2, my + 1, fonts.textGlyph(0, '/'), red);
        cells.put(mx + 2, my + 1, fonts.textGlyph(0, '\\'), red);
    }

    // Vida y dash.
    char line[96];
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
        float partial = clampf(stamina_ - i, 0.0f, 1.0f);

        for (int j = 0; j < 4; ++j) {
            bool on = full || j < static_cast<int>(partial * 4);
            cells.put(9 + i * 5 + j, rows - 2, fonts.textGlyph(0, on ? '=' : '-'),
                      full ? rgb(70, 220, 255) : (on ? rgb(50, 130, 170) : rgb(60, 80, 100)));
        }
    }

    // Arma y municion.
    const WeaponType& weapon = level_->weapons[weapon_];
    const std::string& name = weapon.name;
    cells.print(fonts, 0, cols - static_cast<int>(name.size()) - 3, rows - 4,
                name, rgb(255, 205, 90));

    std::snprintf(line, sizeof(line), "%d/%d", ammo_[weapon_], weapon.magazine);
    int shown = std::min(weapon.magazine, 12);
    int ax = cols - 3 - shown;
    Pixel brass = ammo_[weapon_] > 0 ? rgb(255, 215, 90) : rgb(255, 70, 60);

    for (int i = 0; i < shown; ++i) {
        bool loaded = i < ammo_[weapon_] * shown / std::max(1, weapon.magazine);
        cells.put(ax + i, rows - 3, fonts.textGlyph(0, loaded ? '|' : '.'),
                  loaded ? brass : rgb(95, 80, 60));
    }

    cells.print(fonts, 0, ax - static_cast<int>(std::string(line).size()) - 1, rows - 3, line, brass);

    if (weaponState_ == WeaponState::Reloading) {
        float p = clampf(weaponTime_ / weapon.reload, 0.0f, 1.0f);
        const int w = 16;
        cells.print(fonts, 0, mx - 5, my + 3, "RECARGANDO", rgb(120, 220, 255));

        for (int i = 0; i < w; ++i)
            cells.put(mx - w / 2 + i, my + 4, fonts.textGlyph(0, i < static_cast<int>(p * w) ? '#' : '.'),
                      i < static_cast<int>(p * w) ? rgb(70, 200, 255) : rgb(60, 90, 110));
    } else if (ammo_[weapon_] == 0 && fmodf(time_, 0.6f) < 0.35f) {
        cells.print(fonts, 0, mx - 6, my + 3, "SIN MUNICION", rgb(255, 80, 60));
    }

    // Estado de la partida.
    if (tutorialActive_)
        std::snprintf(line, sizeof(line), "TUTORIAL   BAJAS %d", stats_.kills);
    else
        std::snprintf(line, sizeof(line), "OLEADA %d   BAJAS %d", wave_, stats_.kills);

    cells.print(fonts, 0, 2, 1, line, rgb(255, 235, 220));

    if (style_ > 1) {
        Pixel color;
        std::string rank = styleRank(style_, color);
        cells.printBig(fonts, 0, cols - static_cast<int>(rank.size()) * 7 - 2, 1,
                       rank, color, fonts.textGlyph(0, '@'));
    }

    if (tutorialActive_)
        drawTutorial(cells, fonts);

    if (banner_ > 0) {
        float alpha = std::min(1.0f, banner_ * 2.0f);
        Pixel c = rgb(static_cast<int>(255 * alpha), static_cast<int>(200 * alpha),
                      static_cast<int>(90 * alpha));
        int len = textLength(bannerText_);
        int y = tutorialActive_ ? rows / 2 + 7 : 5;

        if (len * 7 <= cols - 4)
            cells.printBig(fonts, 0, (cols - len * 7) / 2, y, bannerText_, c, fonts.textGlyph(0, '#'));
        else
            cells.print(fonts, 0, (cols - len) / 2, y + 2, bannerText_, c);
    }
}

}
