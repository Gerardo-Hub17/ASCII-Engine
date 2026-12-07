#pragma once

#include <string>
#include <vector>

#include "assets/Animation.hpp"
#include "audio/Audio.hpp"
#include "assets/Level.hpp"
#include "core/Input.hpp"
#include "math/Matrix4.hpp"
#include "renderer/CellBuffer.hpp"
#include "renderer/Framebuffer.hpp"
#include "renderer/Rasterizer.hpp"
#include "Navigation.hpp"

namespace ASCIIEngine {

// Contadores de lo que ha hecho el jugador. El tutorial los usa como objetivos.
struct Stats {
    float moveTime = 0;
    float lookAngle = 0;
    int jumps = 0, dashes = 0, slides = 0, slams = 0, wallJumps = 0, pads = 0;
    int shots = 0, reloads = 0, swaps = 0, kills = 0;
};

class Game {
public:
    // withTutorial = false salta directamente a las oleadas.
    void start(const Level* level, const ControlLabels& labels, bool withTutorial = true);
    void setLabels(const ControlLabels& labels) { labels_ = labels; }

    void update(const InputState& input, float dt);
    void renderWorld(Framebuffer& fb, float aspect) const;
    void renderHud(CellBuffer& cells, const FontLibrary& fonts) const;

    // --- consulta ---
    int kills() const { return stats_.kills; }
    float health() const { return health_; }
    int wave() const { return wave_; }
    size_t enemiesAlive() const { return enemies_.size(); }
    const Vector3& position() const { return position_; }
    float yaw() const { return yaw_; }
    float pitch() const { return pitch_; }
    int ammo() const { return ammo_.empty() ? 0 : ammo_[weapon_]; }
    bool reloading() const { return weaponState_ == WeaponState::Reloading; }
    int weaponIndex() const { return weapon_; }
    const Stats& stats() const { return stats_; }
    std::vector<Vector3> enemyPositions() const;

    // --- sonido ---
    void takeSounds(std::vector<SoundEvent>& out);
    float musicIntensity() const;
    bool musicOn() const { return level_ != nullptr && health_ > 0; }
    float eyeHeightNow() const { return eyeY_; }

    // --- tutorial ---
    bool tutorialActive() const { return tutorialActive_; }
    int tutorialStep() const { return tutorialStep_; }
    int tutorialSteps() const;
    float tutorialProgress() const;
    ActionId tutorialHighlight() const;
    void skipTutorial();

    // Para pruebas.
    void debugPlace(const Vector3& position, float yaw, float pitch);
    int debugSpawn(const std::string& type, const Vector3& position, bool alert = true);
    bool debugPose(int enemy, const std::string& clip, float time);   // congela una pose
    int debugEnemyState(int enemy) const;
    const Navigation& navigation() const { return nav_; }

private:
    enum class WeaponState { Ready, Reloading, SwapOut, SwapIn };
    enum class EnemyState { Idle, Chase, Attack, Windup, Charge, Recover };

    // Pose animada de un modelo con partes.
    struct Animated {
        int clip = -2;
        float blend = 1.0f;
        Pose last, prev;
        std::vector<Matrix4> mats;
    };

    struct Enemy {
        int type = 0;
        Vector3 position;
        Vector3 knock;
        float health = 1;
        float yaw = 0;
        float fall = 0;
        float flash = 0;
        float cooldown = 0.5f;
        float stateTime = 0;
        float walkTime = 0;
        float idleDelay = 0.8f;
        bool alert = false;
        bool hitDone = false;
        Vector3 dir;              // direccion bloqueada de la embestida
        float chargeLeft = 0;     // metros por recorrer en la embestida
        float stuck = 0, detour = 0;
        Vector3 lastPosition;
        EnemyState state = EnemyState::Idle;
        Animated anim;
    };

    struct Particle {
        Vector3 position, velocity, color;
        float life, size, gravity;
        uint8_t tag;
    };

    struct DynLight {
        Vector3 position, color;
        float radius, life, maxLife;
    };

    const Level* level_ = nullptr;
    Navigation nav_;
    ControlLabels labels_;

    // jugador
    Vector3 position_, velocity_;
    float yaw_ = 0, pitch_ = 0;
    float health_ = 100, stamina_ = 3;
    bool grounded_ = false, sliding_ = false, slamming_ = false;
    Vector3 wallNormal_;
    float wallTimer_ = 0;
    int wallJumps_ = 0;
    float dashTimer_ = 0;
    Vector3 dashDirection_;
    float lastVy_ = 0;
    float stepDistance_ = 0;

    // camara
    float eyeY_ = 1.55f, roll_ = 0, fov_ = 1.3f, kickPitch_ = 0, landDip_ = 0;
    float bob_ = 0, shake_ = 0, hurt_ = 0, time_ = 0, speedFx_ = 0;
    float swayX_ = 0, swayY_ = 0;

    // arma
    int weapon_ = 0, pendingWeapon_ = 0;
    WeaponState weaponState_ = WeaponState::Ready;
    float weaponTime_ = 0, cooldown_ = 0, fireTime_ = 9, muzzle_ = 0, hitMarker_ = 0;
    bool ejected_ = false;
    std::vector<int> ammo_;
    Animated weaponAnim_;

    // partida
    Stats stats_;
    float style_ = 0;
    int wave_ = 1;
    float waveTimer_ = 0, banner_ = 0;
    std::string bannerText_;
    uint32_t random_ = 0x1234567u;
    std::vector<SoundEvent> sounds_;
    bool deathPlayed_ = false;
    float stepSide_ = 0;
    InputState previous_;
    std::vector<Enemy> enemies_;
    std::vector<Particle> particles_;
    std::vector<DynLight> lights_;        // transitorias
    std::vector<DynLight> frameLights_;   // transitorias + llamas (de este cuadro)
    uint8_t particleTag_ = 0;

    // tutorial
    bool tutorialActive_ = false;
    int tutorialStep_ = 0;
    Stats stepStart_;
    float stepTime_ = 0;
    float stepDone_ = -1;
    int stepSpawned_ = 0;

    float randomUnit();
    Vector3 forward() const;
    Vector3 eyePosition() const;
    Matrix4 cameraRotation() const;
    Matrix4 weaponBase() const;
    Vector3 muzzleView() const;

    void movePlayer(const InputState& input, float dt);
    void updateWeapon(const InputState& input, float dt);
    void updateCamera(const InputState& input, float dt);
    void updateEnemies(float dt);
    void updateEffects(float dt);
    void updateTutorial(float dt);
    void fire();
    void startReload();
    void spawnWave();
    void spawnEnemy(int type, const Vector3& at, bool alert);
    void beginStep();
    void finishTutorial();
    float stepProgress(const TutorialStep& step) const;

    void emit(const Vector3& at, const Vector3& velocity, const Vector3& color,
              float life, float size, float gravity);
    void burst(const Vector3& at, const Vector3& color, int count, float speed, float size);
    void dust(const Vector3& at, int count, float speed);
    void addLight(const Vector3& at, const Vector3& color, float radius, float life);
    Vector3 dynamicLight(const Vector3& position, const Vector3& normal,
                         const Vector3& albedo) const;
    void showBanner(const std::string& text, float seconds);

    void poseEnemy(Enemy& e, float dt, int clip, float clipTime, float blend = 0.16f);
    void sound(Sfx id, const Vector3& at, float volume = 1.0f, float pitch = 1.0f);
    void sound2d(Sfx id, float volume = 1.0f, float pitch = 1.0f);
    void poseWeapon(float dt);
    static void advance(Animated& a, const Animation& anim, int clip, float clipTime,
                        float dt, float blendTime);

    bool moveBox(Vector3& p, const Vector3& delta, float radius, float height,
                 Vector3* wall, bool* ceiling) const;

    void drawTutorial(CellBuffer& cells, const FontLibrary& fonts) const;
    std::string expand(const std::string& text) const;
};

}
