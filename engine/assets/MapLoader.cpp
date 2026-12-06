// Formato de nivel .aemap (texto). Ver docs/ASSET_FORMATS.md.
#include <algorithm>
#include <cmath>

#include "Level.hpp"
#include "Text.hpp"

namespace ASCIIEngine {

namespace {

Vector3 vec(const std::vector<std::string>& w, size_t i) {
    return {toFloat(w, i), toFloat(w, i + 1), toFloat(w, i + 2)};
}

int dominantAxis(const Vector3& n) {
    float x = std::fabs(n.x), y = std::fabs(n.y), z = std::fabs(n.z);

    if (y >= x && y >= z) return 1;
    return x >= z ? 0 : 2;
}

constexpr float DEG = 3.14159265f / 180.0f;

}

Vector3 Level::shade(const Vector3& position, const Vector3& normal,
                     const Vector3& albedo, float emissive) const {
    if (emissive > 0.0f)
        return albedo * (0.6f + emissive);

    float sun = std::max(0.0f, Vector3::dot(normal, sunDirection));
    Vector3 light = ambient + sunColor * sun;

    for (const Light& l : lights) {
        Vector3 d = l.position - position;
        float dist2 = Vector3::dot(d, d);

        if (dist2 >= l.radius * l.radius)
            continue;

        float dist = std::sqrt(dist2);
        float falloff = 1.0f - dist / l.radius;
        float facing = dist > 0.001f ? Vector3::dot(normal, d) / dist : 1.0f;

        light += l.color * (falloff * falloff * std::max(0.15f, facing) * 2.0f);
    }

    return albedo.mul(light);
}

void Level::addTriangle(const Vector3 p[3], const Vector3 color[3], uint16_t material) {
    BakedTriangle t;
    t.normal = Vector3::cross(p[1] - p[0], p[2] - p[0]).normalized();
    t.axis = dominantAxis(t.normal);
    t.material = material;

    for (int i = 0; i < 3; ++i) {
        t.p[i] = p[i];
        t.color[i] = color[i];
    }

    geometry.push_back(t);
}

void Level::addBox(const Box& b, uint16_t material) {
    const Vector3 a = b.min, c = b.max;
    const Vector3 faces[6][4] = {
        {{c.x, a.y, c.z}, {c.x, a.y, a.z}, {c.x, c.y, a.z}, {c.x, c.y, c.z}},
        {{a.x, a.y, a.z}, {a.x, a.y, c.z}, {a.x, c.y, c.z}, {a.x, c.y, a.z}},
        {{a.x, c.y, c.z}, {c.x, c.y, c.z}, {c.x, c.y, a.z}, {a.x, c.y, a.z}},
        {{a.x, a.y, a.z}, {c.x, a.y, a.z}, {c.x, a.y, c.z}, {a.x, a.y, c.z}},
        {{a.x, a.y, c.z}, {c.x, a.y, c.z}, {c.x, c.y, c.z}, {a.x, c.y, c.z}},
        {{c.x, a.y, a.z}, {a.x, a.y, a.z}, {a.x, c.y, a.z}, {c.x, c.y, a.z}},
    };
    const Vector3 white[3] = {{1, 1, 1}, {1, 1, 1}, {1, 1, 1}};

    // Las caras grandes se subdividen para que la luz por vertice se note.
    for (const auto& f : faces) {
        Vector3 u = f[1] - f[0];
        Vector3 v = f[3] - f[0];
        int nu = std::max(1, std::min(48, static_cast<int>(std::ceil(u.length() / 2.0f))));
        int nv = std::max(1, std::min(48, static_cast<int>(std::ceil(v.length() / 2.0f))));

        for (int j = 0; j < nv; ++j) {
            for (int i = 0; i < nu; ++i) {
                Vector3 p00 = f[0] + u * (float(i) / nu) + v * (float(j) / nv);
                Vector3 p10 = f[0] + u * (float(i + 1) / nu) + v * (float(j) / nv);
                Vector3 p11 = f[0] + u * (float(i + 1) / nu) + v * (float(j + 1) / nv);
                Vector3 p01 = f[0] + u * (float(i) / nu) + v * (float(j + 1) / nv);

                const Vector3 t1[3] = {p00, p10, p11};
                const Vector3 t2[3] = {p00, p11, p01};
                addTriangle(t1, white, material);
                addTriangle(t2, white, material);
            }
        }
    }
}

bool Level::load(const FileSystem& fs, FontLibrary& fonts,
                 const std::string& mapPath, std::string& error) {
    std::string text;

    if (!fs.read(mapPath, text)) {
        error = "no se pudo leer " + mapPath;
        return false;
    }

    *this = Level{};

    Material fallback;
    fallback.name = "default";
    materials.push_back(fallback);

    LineReader reader(text);
    std::vector<std::string> w;

    auto fail = [&](const std::string& why) {
        error = mapPath + ":" + std::to_string(reader.line()) + ": " + why;
        return false;
    };

    while (reader.next(w)) {
        const std::string& cmd = w[0];

        if (cmd == "mtllib" && w.size() > 1) {
            if (!loadMaterials(fs, fonts, w[1], error))
                return false;
        } else if (cmd == "spawn") {
            spawn = vec(w, 1);
            spawnYaw = toFloat(w, 4) * DEG;
        } else if (cmd == "ambient") {
            ambient = vec(w, 1);
        } else if (cmd == "sun") {
            sunDirection = vec(w, 1).normalized();
            sunColor = vec(w, 4);
        } else if (cmd == "sky") {
            skyTop = vec(w, 1);
            skyHorizon = vec(w, 4);

            if (w.size() > 7) {
                skyFont = fontId(fs, fonts, w[7], error);

                if (skyFont < 0)
                    return false;
            }
        } else if (cmd == "fog") {
            fog.color = vec(w, 1);
            fog.start = toFloat(w, 4, 10);
            fog.end = toFloat(w, 5, 60);
        } else if (cmd == "light") {
            lights.push_back({vec(w, 1), vec(w, 4), toFloat(w, 7, 8)});
        } else if (cmd == "box" && w.size() >= 8) {
            Vector3 p = vec(w, 1), q = vec(w, 4);
            Box b{{std::min(p.x, q.x), std::min(p.y, q.y), std::min(p.z, q.z)},
                  {std::max(p.x, q.x), std::max(p.y, q.y), std::max(p.z, q.z)}};
            int m = findMaterial(w[7]);

            if (m < 0)
                return fail("material desconocido: " + w[7]);

            addBox(b, static_cast<uint16_t>(m));

            if (w.size() <= 8 || w[8] != "nosolid")
                solids.push_back(b);
        } else if (cmd == "model" && w.size() >= 7) {
            // model archivo x y z giro escala [solid]
            int id = loadMesh(fs, fonts, w[1], error);

            if (id < 0)
                return false;

            Vector3 at = vec(w, 2);
            float yaw = toFloat(w, 5) * DEG;
            float scale = toFloat(w, 6, 1);
            float c = std::cos(yaw), s = std::sin(yaw);
            Box bounds{{1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}};

            for (const Triangle& tri : meshes[id].triangles) {
                Vector3 p[3];

                for (int k = 0; k < 3; ++k) {
                    Vector3 l = tri.p[k] * scale;
                    p[k] = Vector3(c * l.x + s * l.z, l.y, -s * l.x + c * l.z) + at;
                    bounds.min = {std::min(bounds.min.x, p[k].x),
                                  std::min(bounds.min.y, p[k].y),
                                  std::min(bounds.min.z, p[k].z)};
                    bounds.max = {std::max(bounds.max.x, p[k].x),
                                  std::max(bounds.max.y, p[k].y),
                                  std::max(bounds.max.z, p[k].z)};
                }

                addTriangle(p, tri.color, tri.material);
            }

            if (w.size() > 7 && w[7] == "solid")
                solids.push_back(bounds);
        } else if (cmd == "enemytype" && w.size() >= 7) {
            // enemytype nombre modelo vida velocidad dano puntos
            EnemyType e;
            e.name = w[1];
            e.mesh = loadMesh(fs, fonts, w[2], error);

            if (e.mesh < 0)
                return false;

            e.health = toFloat(w, 3, 3);
            e.speed = toFloat(w, 4, 4);
            e.damage = toFloat(w, 5, 10);
            e.score = static_cast<int>(toFloat(w, 6, 30));
            enemyTypes.push_back(e);
        } else if (cmd == "enemy" && w.size() >= 5) {
            int type = -1;

            for (size_t i = 0; i < enemyTypes.size(); ++i)
                if (enemyTypes[i].name == w[1])
                    type = static_cast<int>(i);

            if (type < 0)
                return fail("tipo de enemigo desconocido: " + w[1]);

            enemies.push_back({type, vec(w, 2)});
        } else if (cmd == "weapon" && w.size() >= 7) {
            // weapon nombre modelo dano perdigones dispersion cadencia
            WeaponType g;
            g.name = w[1];
            g.mesh = loadMesh(fs, fonts, w[2], error);

            if (g.mesh < 0)
                return false;

            g.damage = toFloat(w, 3, 1);
            g.pellets = std::max(1, std::min(32, static_cast<int>(toFloat(w, 4, 1))));
            g.spread = toFloat(w, 5);
            g.cooldown = toFloat(w, 6, 0.4f);
            weapons.push_back(g);
        } else if (cmd == "jumppad") {
            jumpPads.push_back({vec(w, 1), toFloat(w, 4, 16)});
        } else {
            return fail("orden desconocida o incompleta: " + cmd);
        }
    }

    // La luz estatica se calcula una sola vez, al cargar.
    for (BakedTriangle& t : geometry) {
        const Material& m = materials[t.material];

        for (int i = 0; i < 3; ++i)
            t.color[i] = shade(t.p[i], t.normal, m.color.mul(t.color[i]), m.emissive);
    }

    if (geometry.empty() || weapons.empty())
        return fail("el mapa necesita geometria y al menos un arma");

    return true;
}

}
