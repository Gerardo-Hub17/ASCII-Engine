#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "FileSystem.hpp"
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
};

struct Mesh {
    std::string name;
    std::vector<Triangle> triangles;
    Vector3 boundsMin;
    Vector3 boundsMax;
};

struct BakedTriangle {
    Vector3 p[3];
    Vector3 color[3];
    Vector3 normal;
    uint16_t material = 0;
    int axis = 1;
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
    int mesh = -1;
    float health = 3.0f;
    float speed = 4.0f;
    float damage = 10.0f;
    int score = 30;
};

struct EnemySpawn {
    int type = 0;
    Vector3 position;
};

struct WeaponType {
    std::string name;
    int mesh = -1;
    float damage = 1.0f;
    int pellets = 1;
    float spread = 0.0f;
    float cooldown = 0.4f;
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

    int findMaterial(const std::string& name) const;

    // Luz estatica de un punto de una superficie.
    Vector3 shade(const Vector3& position, const Vector3& normal,
                  const Vector3& albedo, float emissive) const;

private:
    int fontId(const FileSystem& fs, FontLibrary& fonts,
               const std::string& name, std::string& error);
    void addTriangle(const Vector3 p[3], const Vector3 color[3], uint16_t material);
    void addBox(const Box& box, uint16_t material);
};

}
