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
    int punches = 0, punchHits = 0, grabs = 0, throws = 0, pickups = 0;
};

// Lo que el jugador se lleva de un nivel al siguiente.
struct Carry {
    bool valid = false;
    int weapon = 0;
    std::vector<int> ammo, reserve;
};

class Game {
public:
    // withTutorial = false salta directamente a las oleadas (o al nivel de campaña).
    // carry: arrastra vida, balas y estadisticas del nivel anterior.
    void start(const Level* level, const ControlLabels& labels, bool withTutorial = true,
               const Carry* carry = nullptr);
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
    int reserve(int weapon) const { return weapon >= 0 && weapon < static_cast<int>(reserve_.size()) ? reserve_[weapon] : 0; }
    bool holding() const { return heldId_ >= 0; }
    size_t pickupsOnGround() const { return pickups_.size(); }
    std::vector<Vector3> pickupPositions() const;
    float slideEnergy() const { return slideEnergy_; }
    bool sliding() const { return sliding_; }
    bool reloading() const { return weaponState_ == WeaponState::Reloading; }
    int weaponIndex() const { return weapon_; }
    const Stats& stats() const { return stats_; }
    std::vector<Vector3> enemyPositions() const;

    // --- campaña ---
    // Cuando un nivel termina (tutorial o salida) pide el siguiente aqui; el motor lo carga.
    const std::string& levelRequest() const { return levelRequest_; }
    void clearLevelRequest() { levelRequest_.clear(); }
    Carry carry() const;
    bool levelComplete() const { return levelDone_; }
    std::string levelTitle() const { return level_ ? level_->title : std::string(); }
    int deaths() const { return deaths_; }
    float levelTime() const { return levelTime_; }
    int checkpointIndex() const { return checkpoint_; }
    int encounterCount() const { return static_cast<int>(enc_.size()); }
    int encountersDone() const;
    int activeEncounter() const { return activeEncounter_; }
    bool gateClosed(int gate) const;
    bool bossAlive() const;
    float bossHealth() const;               // 0..1 (0 si no hay jefe)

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
    float debugEnemyHealth(int enemy) const;
    Vector3 debugEnemyPosition(int enemy) const;
    void debugSetAmmo(int weapon, int magazine, int reserve);
    void debugDropAmmo(int weapon, const Vector3& at);
    void debugTutorialStep(int step) {
        if (tutorialActive_ && step >= 0 && step < tutorialSteps()) {
            tutorialStep_ = step;
            beginStep();
        }
    }
    void debugClearEnemies() { enemies_.clear(); heldId_ = -1; }
    const Navigation& navigation() const { return nav_; }
    int debugEnemyCount() const { return static_cast<int>(enemies_.size()); }
    int debugEnemyEncounter(int enemy) const;
    void debugHurtEnemy(int enemy, float amount);
    void debugSetHealth(float health) { health_ = health; }
    size_t debugWaveCount() const { return waves_.size(); }
    float debugWaveRadius() const { return waves_.empty() ? -1.0f : waves_[0].radius; }
    void debugVelocity(const Vector3& v) { velocity_ = v; }

private:
    enum class WeaponState { Ready, Reloading, SwapOut, SwapIn };
    enum class EnemyState { Idle, Chase, Attack, Windup, Charge, Recover, Held, Slam, Roar };

    // Pose animada de un modelo con partes.
    struct Animated {
        int clip = -2;
        float blend = 1.0f;
        Pose last, prev;
        std::vector<Matrix4> mats;
    };

    struct Enemy {
        int id = 0;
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

        bool onGround = true;
        float hopRest = 0.2f, hopClock = 0;   // muñecos: reposo entre saltos y reloj de la animacion
        bool thrown = false;                  // lanzado por el jugador (daña al chocar)
        float thrownTime = 0;

        int encounter = -1;       // encuentro de campaña al que pertenece (-1 = ninguno)
        float maxHealth = 1;
        bool enraged = false;     // jefe en su segunda fase
        bool roared = false;
    };

    // Estado de cada encuentro del nivel.
    struct EncounterState {
        bool started = false, done = false;
        int wave = 0, waves = 1;
        float delay = 0;          // pausa entre oleadas
    };

    // Onda de choque del jefe: un anillo que se expande y se esquiva saltando.
    struct Shockwave {
        Vector3 center;
        float radius = 0, speed = 14, maxRadius = 15, damage = 25, y = 0;
        bool hit = false;
    };

    struct PendingSpawn {
        int type = 0;
        Vector3 at;
        int encounter = -1;
        bool alert = true;
    };

    // Paquete de balas en el suelo.
    struct Pickup {
        Vector3 position, velocity;
        int weapon = 0;
        int amount = 0;
        float age = 0;
        float life = 25.0f;       // segundos antes de desaparecer (<0 = permanente)
        int fixedId = -1;         // paquete colocado en el mapa (no vuelve a aparecer al cogerlo)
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
    float slideEnergy_ = 1.0f;    // el deslizamiento se agota y se recupera
    bool slideLocked_ = false;

    // camara
    float eyeY_ = 1.55f, roll_ = 0, fov_ = 1.3f, kickPitch_ = 0, landDip_ = 0;
    float bob_ = 0, shake_ = 0, hurt_ = 0, time_ = 0, speedFx_ = 0;
    float swayX_ = 0, swayY_ = 0;

    // arma
    int weapon_ = 0, pendingWeapon_ = 0;
    WeaponState weaponState_ = WeaponState::Ready;
    float weaponTime_ = 0, cooldown_ = 0, fireTime_ = 9, muzzle_ = 0, hitMarker_ = 0;
    bool ejected_ = false;
    std::vector<int> ammo_;       // balas en el cargador de cada arma
    std::vector<int> reserve_;    // balas de repuesto de cada arma
    Animated weaponAnim_;

    // puños
    int punchHand_ = 0;
    float punchDelay_ = -1;       // tiempo hasta que el golpe conecta (<0 = ninguno)
    bool punchOnHeld_ = false;
    int fistClip_ = -1;           // clip del golpe/agarre en curso
    float fistTime_ = 9;
    int heldId_ = -1;             // enemigo agarrado
    float holdTime_ = 0;
    float hitStop_ = 0;           // congelado breve al conectar un golpe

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
    std::vector<Pickup> pickups_;
    int nextEnemyId_ = 1;
    std::string noticeText_;
    float notice_ = 0;
    std::vector<DynLight> lights_;        // transitorias
    std::vector<DynLight> frameLights_;   // transitorias + llamas (de este cuadro)
    uint8_t particleTag_ = 0;

    // campaña
    std::vector<EncounterState> enc_;
    std::vector<char> gateClosed_;
    std::vector<Box> solids_;             // solidos del mapa + puertas cerradas
    size_t baseSolids_ = 0;
    std::vector<char> ammoTaken_;
    std::vector<Shockwave> waves_;
    std::vector<PendingSpawn> pending_;
    int activeEncounter_ = -1;
    int checkpoint_ = -1;
    Vector3 respawnPosition_;
    float respawnYaw_ = 0;
    int deaths_ = 0;
    float levelTime_ = 0;
    float handoff_ = -1;                  // cuenta atras para pasar al siguiente nivel
    bool levelDone_ = false;
    float levelDoneTime_ = 0;
    std::string levelRequest_;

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
    void updateFists(const InputState& input, bool grabPressed, float dt);
    void punch(bool onHeld);
    void resolvePunch();
    void tryGrab();
    void throwHeld();
    void releaseHeld(bool stun);
    Enemy* findEnemy(int id);
    void dropAmmo(const Vector3& at, int weapon, bool permanent = false);
    void maybeDrop(const Enemy& e);
    void updatePickups(float dt);
    void showNotice(const std::string& text, float seconds = 1.6f);
    bool wallBetween(const Vector3& from, const Vector3& to) const;
    void spawnWave();
    void spawnEnemy(int type, const Vector3& at, bool alert, int encounter = -1);
    void updateCampaign(float dt);
    void startEncounter(int index);
    void spawnEncounterWave(int index);
    void finishEncounter(int index);
    void rebuildSolids();
    void respawn();
    void updateShockwaves(float dt);
    void bossStrike(Enemy& e, const EnemyType& type, float distance);
    void drawCampaignHud(CellBuffer& cells, const FontLibrary& fonts) const;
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
