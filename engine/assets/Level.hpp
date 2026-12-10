#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Animation.hpp"
#include "FileSystem.hpp"
#include "Tutorial.hpp"
#include "../math/Vector3.hpp"
#include "../renderer/GlyphFont.hpp"
#include "../renderer/Rasterizer.hpp"

namespace ASCIIEngine {

struct Material {
    std::string name;
    Vector3 color{0.8f, 0.8f, 0.8f};
    float emissive = 0.0f;
    Surface surface;
};

struct Triangle {
    Vector3 p[3];
    Vector3 color[3];          // color de vertice (blanco si no hay)
    uint16_t material = 0;
    uint8_t part = 0;          // indice en Mesh::parts (0 = root)
};

struct Mesh {
    std::string name;
    std::vector<Triangle> triangles;
    std::vector<std::string> parts{"root"};   // objetos "o" del .obj
    Vector3 boundsMin;
    Vector3 boundsMax;
};

struct BakedTriangle {
    Vector3 p[3];
    Vector3 tint[3];           // color de vertice original
    Vector3 color[3];          // luz estatica ya aplicada
    Vector3 normal;
    Vector3 center;
    float radius = 0;
    uint16_t material = 0;
    int axis = 1;
};

// Modelo + animacion + a que parte de la animacion corresponde cada parte del modelo.
struct Rig {
    int mesh = -1;
    int anim = -1;
    std::vector<int> partMap;
};

struct Box {
    Vector3 min;
    Vector3 max;
};

struct Light {
    Vector3 position;
    Vector3 color;
    float radius = 8.0f;
};

struct EnemyType {
    std::string name;
    Rig rig;
    float health = 3.0f;
    float speed = 4.0f;
    float damage = 10.0f;
    int score = 30;
    float range = 1.6f;      // distancia a la que ataca
    float sight = 24.0f;     // distancia a la que te nota
    float hit = 0.5f;        // en que parte (0..1) de la animacion de ataque golpea
    int clipIdle = -1, clipWalk = -1, clipAttack = -1;

    float radius = 0.45f;     // tamaño de colision (metros)
    float height = 1.8f;

    // style=charge: se agacha, hace una pausa y embiste en linea recta (como un toro).
    bool charger = false;
    float trigger = 9.0f;     // distancia maxima a la que empieza a prepararse
    float chargeSpeed = 15.0f;
    float chargeTime = 0.55f; // segundos maximos de embestida
    int clipWindup = -1, clipCharge = -1, clipRecover = -1;

    // style=hop: avanza a saltos (muñeco de trapo) y ataca de cabezazo.
    bool hopper = false;
    float hopTime = 0.25f;    // segundos que se agacha en el suelo antes de cada salto
    float hopPower = 6.0f;    // impulso vertical de cada salto
    int clipHeld = -1;        // clip mientras el jugador lo tiene agarrado

    // Cargador con ataque cercano: si el jugador esta a `range` usa el clip `attack` (cornada,
    // hachazo) en vez de preparar la embestida. Solo si el modelo tiene ese clip.
    // style=boss: jefe. Embiste, golpea, lanza una onda de choque y al bajar de `phase2`
    // de vida ruge, se enfurece e invoca `summonCount` enemigos de tipo `summon`.
    bool boss = false;
    float slamDamage = 28.0f;     // danio de la onda de choque
    float slamRadius = 15.0f;     // hasta donde llega
    float phase2 = 0.5f;          // fraccion de vida a la que se enfurece
    std::string summon;           // tipo que invoca
    int summonCount = 3;
    int clipRoar = -1, clipSlam = -1;

    float drop = 0.0f;        // probabilidad de soltar balas al morir (0..1)
    Vector3 gore{0.95f, 0.02f, 0.02f};   // color de la "sangre" (paja, tela...)
    bool grabbable = true;    // los puños pueden agarrarlo
};

struct EnemySpawn {
    int type = 0;
    Vector3 position;
};

// --- Campaña: niveles lineales con encuentros, puertas y puntos de control ---

// Caja que se puede cerrar (reja, portón). Cerrada bloquea el paso y se dibuja.
struct Gate {
    std::string name;
    Box box;
    int material = 0;
    bool startClosed = false;
    std::vector<BakedTriangle> triangles;   // se dibuja mientras esta cerrada
};

struct EncounterFoe {
    int wave = 1;             // oleada dentro del encuentro (1, 2, 3...)
    int type = 0;
    Vector3 position;
};

// Zona de combate: al entrar el jugador salen los enemigos y se cierran las puertas
// `lock`; al vencer a todos (todas las oleadas) se abren `lock` y `open`.
struct Encounter {
    std::string name;
    Box area;
    std::vector<EncounterFoe> foes;
    std::vector<int> lock;
    std::vector<int> open;
    std::string banner;
    bool boss = false;
};

struct Checkpoint {
    Vector3 position;
    float yaw = 0.0f;
};

struct StaticAmmo {
    int weapon = 0;
    Vector3 position;
};

struct WeaponType {
    std::string name;
    Rig rig;
    float damage = 1.0f;
    int pellets = 1;
    float spread = 0.0f;
    float cooldown = 0.4f;
    int magazine = 6;
    float reload = 1.5f;
    int clipIdle = -1, clipWalk = -1, clipFire = -1, clipReload = -1,
        clipSwapIn = -1, clipSwapOut = -1;
    Vector3 muzzle;

    // Municion: `magazine` es el cargador; `reserveMax` las balas de repuesto que se
    // pueden llevar. Los paquetes del suelo traen `pack` balas.
    int reserveMax = 0;
    int reserveStart = 0;
    int pack = 0;
    int pickupMesh = -1;      // modelo del paquete de balas (sin animacion)

    // style=fists: golpea y agarra en vez de disparar.
    bool fists = false;
    float reach = 2.4f;       // alcance del golpe (metros)
    float knock = 5.0f;       // empuje al golpear
    int clipFire2 = -1, clipGrab = -1, clipHold = -1, clipThrow = -1;
};

// Luz dinamica fija del mapa que parpadea (antorchas, brasas).
struct Flame {
    Vector3 position;
    Vector3 color;
    float radius = 8.0f;
    float speed = 6.0f;
};

struct JumpPad {
    Vector3 position;
    float power = 16.0f;
};

// Todo lo que describe un nivel. Sale de archivos .aemap, .obj y .mtl.
class Level {
public:
    std::vector<Material> materials;
    std::vector<Mesh> meshes;
    std::vector<BakedTriangle> geometry;
    std::vector<Box> solids;
    std::vector<Light> lights;
    std::vector<EnemyType> enemyTypes;
    std::vector<EnemySpawn> enemies;
    std::vector<WeaponType> weapons;
    std::vector<JumpPad> jumpPads;
    std::vector<Flame> flames;
    std::vector<Animation> animations;
    TutorialScript tutorial;
    bool hasTutorial = false;

    // Campaña.
    std::vector<Gate> gates;
    std::vector<Encounter> encounters;
    std::vector<Checkpoint> checkpoints;
    std::vector<StaticAmmo> ammoPacks;
    bool hasExit = false;
    Box exitArea;
    std::string next;                 // nivel que se carga al terminar este (tutorial o salida)
    std::string title;                // "NIVEL 1 - LA PLAZA"
    bool embers = true;               // brasas en el cielo
    bool sunDisc = false;             // disco del sol en el cielo
    bool clouds = false;              // nubes
    bool campaign() const { return !encounters.empty() || hasExit; }

    Vector3 spawn{0, 0, 0};
    float spawnYaw = 0.0f;
    Vector3 ambient{0.35f, 0.32f, 0.34f};
    Vector3 sunDirection{0.4f, 0.8f, 0.3f};
    Vector3 sunColor{0.6f, 0.55f, 0.5f};
    Vector3 skyTop{0.05f, 0.0f, 0.08f};
    Vector3 skyHorizon{0.45f, 0.05f, 0.03f};
    int skyFont = 0;
    Fog fog;

    bool load(const FileSystem& fs, FontLibrary& fonts,
              const std::string& mapPath, std::string& error);

    // Devuelve el indice de la malla, cargandola si hace falta.
    int loadMesh(const FileSystem& fs, FontLibrary& fonts,
                 const std::string& path, std::string& error);

    bool loadMaterials(const FileSystem& fs, FontLibrary& fonts,
                       const std::string& path, std::string& error);

    // Devuelve el indice de la animacion, cargandola si hace falta.
    int loadAnimation(const FileSystem& fs, const std::string& path, std::string& error);

    // Modelo + animacion listos para usar.
    bool loadRig(const FileSystem& fs, FontLibrary& fonts, const std::string& meshPath,
                 const std::string& animPath, Rig& out, std::string& error);

    int findEnemyType(const std::string& name) const;
    int findWeapon(const std::string& name) const;

    int findMaterial(const std::string& name) const;

    // Luz estatica de un punto de una superficie.
    Vector3 shade(const Vector3& position, const Vector3& normal,
                  const Vector3& albedo, float emissive) const;

private:
    // Lee un .aemap (tambien los incluidos con `include`).
    bool parse(const FileSystem& fs, FontLibrary& fonts, const std::string& mapPath,
               std::string& error, int depth);
    int fontId(const FileSystem& fs, FontLibrary& fonts,
               const std::string& name, std::string& error);
    void addTriangle(const Vector3 p[3], const Vector3 color[3], uint16_t material);
    void addBox(const Box& box, uint16_t material);
};

}
