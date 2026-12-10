// Formato de nivel .aemap (texto). Ver docs/ASSET_FORMATS.md.
#include <algorithm>
#include <cstdio>
#include <cmath>
#include <cstdlib>

#include "Level.hpp"
#include "Text.hpp"

namespace ASCIIEngine {

namespace {

Vector3 vec(const std::vector<std::string>& w, size_t i) {
    return {toFloat(w, i), toFloat(w, i + 1), toFloat(w, i + 2)};
}

std::string rest(const std::vector<std::string>& w, size_t from) {
    std::string out;

    for (size_t i = from; i < w.size(); ++i) {
        if (i > from)
            out += ' ';

        out += w[i];
    }

    return out;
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
        t.tint[i] = color[i];
        t.color[i] = color[i];
    }

    t.center = (p[0] + p[1] + p[2]) * (1.0f / 3.0f);

    for (int i = 0; i < 3; ++i)
        t.radius = std::max(t.radius, (p[i] - t.center).length());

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
    *this = Level{};

    Material fallback;
    fallback.name = "default";
    materials.push_back(fallback);

    if (!parse(fs, fonts, mapPath, error, 0))
        return false;

    // La luz estatica se calcula una sola vez, al cargar.
    for (BakedTriangle& t : geometry) {
        const Material& m = materials[t.material];

        for (int i = 0; i < 3; ++i)
            t.color[i] = shade(t.p[i], t.normal, m.color.mul(t.tint[i]), m.emissive);
    }

    for (Gate& g : gates) {
        for (BakedTriangle& t : g.triangles) {
            const Material& m = materials[t.material];

            for (int i = 0; i < 3; ++i)
                t.color[i] = shade(t.p[i], t.normal, m.color.mul(t.tint[i]), m.emissive);
        }
    }

    if (geometry.empty() || weapons.empty()) {
        error = mapPath + ": el mapa necesita geometria y al menos un arma";
        return false;
    }

    for (const TutorialStep& step : tutorial.steps) {
        for (const TutorialSpawn& sp : step.spawns)
            if (findEnemyType(sp.type) < 0) {
                error = tutorial.path + ": tipo de enemigo desconocido: " + sp.type;
                return false;
            }

        if (!step.enemy.empty() && findEnemyType(step.enemy) < 0) {
            error = tutorial.path + ": tipo de enemigo desconocido: " + step.enemy;
            return false;
        }

        if (!step.weapon.empty() && findWeapon(step.weapon) < 0) {
            error = tutorial.path + ": arma desconocida: " + step.weapon;
            return false;
        }
    }

    for (const EnemyType& t : enemyTypes)
        if (!t.summon.empty() && findEnemyType(t.summon) < 0) {
            error = mapPath + ": " + t.name + " invoca un tipo desconocido: " + t.summon;
            return false;
        }

    return true;
}

bool Level::parse(const FileSystem& fs, FontLibrary& fonts, const std::string& mapPath,
                  std::string& error, int depth) {
    std::string text;

    if (depth > 4) {
        error = mapPath + ": demasiados include anidados";
        return false;
    }

    if (!fs.read(mapPath, text)) {
        error = "no se pudo leer " + mapPath;
        return false;
    }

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
        } else if (cmd == "enemytype" && w.size() >= 8) {
            // enemytype nombre modelo animacion vida velocidad dano puntos [range=] [sight=] [hit=]
            EnemyType e;
            e.name = w[1];

            if (!loadRig(fs, fonts, w[2], w[3], e.rig, error))
                return false;

            e.health = toFloat(w, 4, 3);
            e.speed = toFloat(w, 5, 4);
            e.damage = toFloat(w, 6, 10);
            e.score = static_cast<int>(toFloat(w, 7, 30));

            for (size_t i = 8; i < w.size(); ++i) {
                size_t eq = w[i].find('=');

                if (eq == std::string::npos)
                    return fail("opcion invalida: " + w[i]);

                std::string key = w[i].substr(0, eq);
                std::string text = w[i].substr(eq + 1);
                float value = static_cast<float>(std::atof(text.c_str()));

                if (key == "style") {
                    if (text == "charge") e.charger = true;
                    else if (text == "hop") e.hopper = true;
                    else if (text == "boss") e.charger = e.boss = true;
                    else if (text != "melee") return fail("style=melee|charge|hop|boss");
                }
                else if (key == "slam") e.slamDamage = std::max(0.0f, value);
                else if (key == "slamradius") e.slamRadius = std::max(2.0f, value);
                else if (key == "phase2") e.phase2 = std::max(0.0f, std::min(0.95f, value));
                else if (key == "summon") e.summon = text;
                else if (key == "summoncount") e.summonCount = std::max(0, std::min(8, static_cast<int>(value)));
                else if (key == "hoptime") e.hopTime = std::max(0.05f, value);
                else if (key == "hop") e.hopPower = std::max(2.0f, value);
                else if (key == "drop") e.drop = std::max(0.0f, std::min(1.0f, value));
                else if (key == "grab") e.grabbable = value != 0.0f;
                else if (key == "gore") {
                    float r = 0, g = 0, b = 0;

                    if (std::sscanf(text.c_str(), "%f,%f,%f", &r, &g, &b) != 3)
                        return fail("gore=r,g,b");

                    e.gore = {r, g, b};
                }
                else if (key == "radius") e.radius = std::max(0.2f, value);
                else if (key == "height") e.height = std::max(0.8f, value);
                else if (key == "trigger") e.trigger = value;
                else if (key == "charge") e.chargeSpeed = std::max(4.0f, value);
                else if (key == "chargetime") e.chargeTime = std::max(0.1f, value);
                else if (key == "range") e.range = value;
                else if (key == "sight") e.sight = value;
                else if (key == "hit") e.hit = std::max(0.05f, std::min(0.95f, value));
                else return fail("opcion desconocida: " + key);
            }

            const Animation& anim = animations[e.rig.anim];
            e.clipIdle = anim.findClip("idle");
            e.clipWalk = anim.findClip("walk");
            e.clipAttack = anim.findClip("attack");
            e.clipWindup = anim.findClip("windup");
            e.clipCharge = anim.findClip("charge");
            e.clipRecover = anim.findClip("recover");
            e.clipHeld = anim.findClip("held");
            e.clipRoar = anim.findClip("roar");
            e.clipSlam = anim.findClip("slam");

            if (e.charger && (e.clipWindup < 0 || e.clipCharge < 0 || e.clipRecover < 0))
                return fail("style=charge necesita los clips windup, charge y recover en " + w[3]);

            enemyTypes.push_back(e);
        } else if (cmd == "enemy" && w.size() >= 5) {
            int type = findEnemyType(w[1]);

            if (type < 0)
                return fail("tipo de enemigo desconocido: " + w[1]);

            enemies.push_back({type, vec(w, 2)});
        } else if (cmd == "weapon" && w.size() >= 10) {
            // weapon nombre modelo animacion dano perdigones dispersion cadencia cargador recarga
            WeaponType g;
            g.name = w[1];

            if (!loadRig(fs, fonts, w[2], w[3], g.rig, error))
                return false;

            g.damage = toFloat(w, 4, 1);
            g.pellets = std::max(1, std::min(32, static_cast<int>(toFloat(w, 5, 1))));
            g.spread = toFloat(w, 6);
            g.cooldown = toFloat(w, 7, 0.4f);
            g.magazine = std::max(1, std::min(30, static_cast<int>(toFloat(w, 8, 6))));
            g.reload = std::max(0.2f, toFloat(w, 9, 1.5f));

            for (size_t i = 10; i < w.size(); ++i) {
                size_t eq = w[i].find('=');

                if (eq == std::string::npos)
                    return fail("opcion invalida: " + w[i]);

                std::string key = w[i].substr(0, eq);
                std::string text = w[i].substr(eq + 1);
                float value = static_cast<float>(std::atof(text.c_str()));

                if (key == "reserve") g.reserveMax = std::max(0, static_cast<int>(value));
                else if (key == "start") g.reserveStart = std::max(0, static_cast<int>(value));
                else if (key == "pack") g.pack = std::max(0, static_cast<int>(value));
                else if (key == "reach") g.reach = std::max(1.0f, value);
                else if (key == "knock") g.knock = value;
                else if (key == "style") {
                    if (text == "fists") g.fists = true;
                    else if (text != "gun") return fail("style=gun|fists");
                }
                else if (key == "pickup") {
                    g.pickupMesh = loadMesh(fs, fonts, text, error);

                    if (g.pickupMesh < 0)
                        return false;
                }
                else return fail("opcion desconocida: " + key);
            }

            g.reserveStart = std::min(g.reserveStart, g.reserveMax);

            const Animation& anim = animations[g.rig.anim];
            g.clipIdle = anim.findClip("idle");
            g.clipWalk = anim.findClip("walk");
            g.clipFire = anim.findClip("fire");
            g.clipReload = anim.findClip("reload");
            g.clipSwapIn = anim.findClip("swap_in");
            g.clipSwapOut = anim.findClip("swap_out");
            g.clipFire2 = anim.findClip("fire2");
            g.clipGrab = anim.findClip("grab");
            g.clipHold = anim.findClip("hold");
            g.clipThrow = anim.findClip("throw");
            g.muzzle = anim.muzzle;
            weapons.push_back(g);
        } else if (cmd == "flame" && w.size() >= 8) {
            flames.push_back({vec(w, 1), vec(w, 4), toFloat(w, 7, 8), toFloat(w, 8, 6)});
        } else if (cmd == "tutorial" && w.size() >= 2) {
            std::string tutorialText;

            if (!fs.read(w[1], tutorialText)) {
                error = "no se pudo leer " + w[1];
                return false;
            }

            if (!tutorial.parse(tutorialText, w[1], error))
                return false;

            hasTutorial = true;
        } else if (cmd == "jumppad") {
            jumpPads.push_back({vec(w, 1), toFloat(w, 4, 16)});
        } else if (cmd == "include" && w.size() >= 2) {
            if (!parse(fs, fonts, w[1], error, depth + 1))
                return false;
        } else if (cmd == "next" && w.size() >= 2) {
            next = w[1];
        } else if (cmd == "title" && w.size() >= 2) {
            title = rest(w, 1);
        } else if (cmd == "embers" && w.size() >= 2) {
            embers = toFloat(w, 1) != 0.0f;
        } else if (cmd == "sundisc" && w.size() >= 2) {
            sunDisc = toFloat(w, 1) != 0.0f;
        } else if (cmd == "clouds" && w.size() >= 2) {
            clouds = toFloat(w, 1) != 0.0f;
        } else if (cmd == "gate" && w.size() >= 9) {
            // gate nombre x0 y0 z0 x1 y1 z1 material [closed]
            Gate g;
            g.name = w[1];
            Vector3 p = vec(w, 2), q = vec(w, 5);
            g.box = {{std::min(p.x, q.x), std::min(p.y, q.y), std::min(p.z, q.z)},
                     {std::max(p.x, q.x), std::max(p.y, q.y), std::max(p.z, q.z)}};
            g.material = findMaterial(w[8]);

            if (g.material < 0)
                return fail("material desconocido: " + w[8]);

            g.startClosed = w.size() > 9 && w[9] == "closed";

            // La reja se dibuja aparte (solo cuando esta cerrada): se genera con el
            // mismo codigo que las cajas del mapa y se desvia de la geometria fija.
            {
                std::vector<BakedTriangle> keep;
                keep.swap(geometry);
                addBox(g.box, static_cast<uint16_t>(g.material));
                g.triangles.swap(geometry);
                geometry.swap(keep);
            }

            gates.push_back(g);
        } else if (cmd == "encounter" && w.size() >= 8) {
            // encounter nombre x0 y0 z0 x1 y1 z1 [lock=a,b] [open=c] [banner=TEXTO_ASI] [boss=1]
            Encounter e;
            e.name = w[1];
            Vector3 p = vec(w, 2), q = vec(w, 5);
            e.area = {{std::min(p.x, q.x), std::min(p.y, q.y), std::min(p.z, q.z)},
                      {std::max(p.x, q.x), std::max(p.y, q.y), std::max(p.z, q.z)}};

            for (size_t i = 8; i < w.size(); ++i) {
                const size_t eq = w[i].find('=');

                if (eq == std::string::npos)
                    return fail("opcion invalida: " + w[i]);

                const std::string key = w[i].substr(0, eq), text = w[i].substr(eq + 1);

                if (key == "lock" || key == "open") {
                    size_t from = 0;

                    while (from <= text.size()) {
                        size_t comma = text.find(',', from);

                        if (comma == std::string::npos)
                            comma = text.size();

                        const std::string name = text.substr(from, comma - from);
                        int found = -1;

                        for (size_t g = 0; g < gates.size(); ++g)
                            if (gates[g].name == name)
                                found = static_cast<int>(g);

                        if (found < 0)
                            return fail("puerta desconocida: " + name + " (definela antes del encuentro)");

                        (key == "lock" ? e.lock : e.open).push_back(found);
                        from = comma + 1;
                    }
                } else if (key == "banner") {
                    e.banner = text;
                    std::replace(e.banner.begin(), e.banner.end(), '_', ' ');
                } else if (key == "boss") {
                    e.boss = std::atoi(text.c_str()) != 0;
                } else {
                    return fail("opcion desconocida: " + key);
                }
            }

            encounters.push_back(e);
        } else if (cmd == "foe" && w.size() >= 6) {
            // foe oleada tipo x y z   (del ultimo encuentro)
            if (encounters.empty())
                return fail("foe va despues de un encounter");

            const int type = findEnemyType(w[2]);

            if (type < 0)
                return fail("tipo de enemigo desconocido: " + w[2]);

            encounters.back().foes.push_back(
                {std::max(1, static_cast<int>(toFloat(w, 1, 1))), type, vec(w, 3)});
        } else if (cmd == "checkpoint" && w.size() >= 4) {
            checkpoints.push_back({vec(w, 1), toFloat(w, 4) * DEG});
        } else if (cmd == "ammopack" && w.size() >= 5) {
            // ammopack arma x y z: paquete fijo de balas
            const int weapon = findWeapon(w[1]);

            if (weapon < 0)
                return fail("arma desconocida: " + w[1]);

            ammoPacks.push_back({weapon, vec(w, 2)});
        } else if (cmd == "exit" && w.size() >= 7) {
            Vector3 p = vec(w, 1), q = vec(w, 4);
            exitArea = {{std::min(p.x, q.x), std::min(p.y, q.y), std::min(p.z, q.z)},
                        {std::max(p.x, q.x), std::max(p.y, q.y), std::max(p.z, q.z)}};
            hasExit = true;
        } else {
            return fail("orden desconocida o incompleta: " + cmd);
        }
    }

    return true;
}

}
