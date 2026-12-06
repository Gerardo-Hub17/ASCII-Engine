// Cargador de Wavefront OBJ + MTL (Blender: Archivo > Exportar > Wavefront).
#include <algorithm>
#include <cstdlib>

#include "Level.hpp"
#include "Text.hpp"

namespace ASCIIEngine {

namespace {

std::string directoryOf(const std::string& path) {
    size_t slash = path.rfind('/');
    return slash == std::string::npos ? "" : path.substr(0, slash + 1);
}

Pattern patternByName(const std::string& n) {
    if (n == "grid") return Pattern::Grid;
    if (n == "brick") return Pattern::Brick;
    if (n == "noise") return Pattern::Noise;
    if (n == "stripes") return Pattern::Stripes;
    return Pattern::None;
}

Vector3 readVector(const std::vector<std::string>& w, size_t i) {
    return {toFloat(w, i), toFloat(w, i + 1), toFloat(w, i + 2)};
}

}

int Level::findMaterial(const std::string& name) const {
    for (size_t i = 0; i < materials.size(); ++i)
        if (materials[i].name == name)
            return static_cast<int>(i);

    return -1;
}

int Level::fontId(const FileSystem& fs, FontLibrary& fonts,
                  const std::string& name, std::string& error) {
    int id = fonts.find(name);

    if (id >= 0)
        return id;

    if (!fonts.load(fs, name, error))
        return -1;

    return fonts.count() - 1;
}

bool Level::loadMaterials(const FileSystem& fs, FontLibrary& fonts,
                          const std::string& path, std::string& error) {
    std::string text;

    if (!fs.read(path, text)) {
        error = "no se pudo leer " + path;
        return false;
    }

    LineReader reader(text);
    std::vector<std::string> w;
    int current = -1;

    while (reader.next(w)) {
        if (w[0] == "newmtl" && w.size() > 1) {
            current = findMaterial(w[1]);

            if (current < 0) {
                Material m;
                m.name = w[1];
                materials.push_back(m);
                current = static_cast<int>(materials.size()) - 1;
            }

            continue;
        }

        if (current < 0)
            continue;

        Material& m = materials[current];

        if (w[0] == "Kd") {
            m.color = readVector(w, 1);
        } else if (w[0] == "Ke") {
            Vector3 e = readVector(w, 1);
            m.emissive = std::max({e.x, e.y, e.z});
        } else if (w[0] == "ae_font" && w.size() > 1) {
            int id = fontId(fs, fonts, w[1], error);

            if (id < 0)
                return false;

            m.surface.tag = static_cast<uint8_t>((m.surface.tag & TAG_OUTLINE) | id);
        } else if (w[0] == "ae_outline") {
            if (toFloat(w, 1) > 0)
                m.surface.tag |= TAG_OUTLINE;
            else
                m.surface.tag &= TAG_FONT_MASK;
        } else if (w[0] == "ae_pattern" && w.size() > 1) {
            m.surface.pattern = patternByName(w[1]);
            m.surface.patternScale = toFloat(w, 2, 2.0f);
        } else if (w[0] == "ae_double") {
            m.surface.doubleSided = toFloat(w, 1) > 0;
        }
    }

    return true;
}

int Level::loadMesh(const FileSystem& fs, FontLibrary& fonts,
                    const std::string& path, std::string& error) {
    for (size_t i = 0; i < meshes.size(); ++i)
        if (meshes[i].name == path)
            return static_cast<int>(i);

    std::string text;

    if (!fs.read(path, text)) {
        error = "no se pudo leer " + path;
        return -1;
    }

    if (materials.empty()) {
        Material m;
        m.name = "default";
        materials.push_back(m);
    }

    Mesh mesh;
    mesh.name = path;

    std::vector<Vector3> positions;
    std::vector<Vector3> colors;
    uint16_t material = 0;
    uint8_t part = 0;

    LineReader reader(text);
    std::vector<std::string> w;

    while (reader.next(w)) {
        if ((w[0] == "o" || w[0] == "g") && w.size() > 1) {
            size_t found = 0;

            while (found < mesh.parts.size() && mesh.parts[found] != w[1])
                ++found;

            if (found == mesh.parts.size()) {
                if (mesh.parts.size() >= 32) {
                    error = path + ": demasiadas partes (maximo 32)";
                    return -1;
                }

                mesh.parts.push_back(w[1]);
            }

            part = static_cast<uint8_t>(found);
        } else if (w[0] == "v" && w.size() >= 4) {
            positions.push_back(readVector(w, 1));
            colors.push_back(w.size() >= 7 ? readVector(w, 4) : Vector3(1, 1, 1));
        } else if (w[0] == "mtllib" && w.size() > 1) {
            if (!loadMaterials(fs, fonts, directoryOf(path) + w[1], error))
                return -1;
        } else if (w[0] == "usemtl" && w.size() > 1) {
            int id = findMaterial(w[1]);
            material = static_cast<uint16_t>(id < 0 ? 0 : id);
        } else if (w[0] == "f" && w.size() >= 4) {
            std::vector<int> face;

            for (size_t i = 1; i < w.size(); ++i) {
                // "v", "v/vt", "v//vn" o "v/vt/vn": solo importa v.
                int index = std::atoi(w[i].c_str());
                index = index < 0 ? static_cast<int>(positions.size()) + index : index - 1;

                if (index < 0 || index >= static_cast<int>(positions.size())) {
                    error = path + ": cara invalida en la linea " +
                            std::to_string(reader.line());
                    return -1;
                }

                face.push_back(index);
            }

            for (size_t i = 1; i + 1 < face.size(); ++i) {
                Triangle t;
                int ids[3] = {face[0], face[i], face[i + 1]};

                for (int k = 0; k < 3; ++k) {
                    t.p[k] = positions[ids[k]];
                    t.color[k] = colors[ids[k]];
                }

                t.material = material;
                t.part = part;
                mesh.triangles.push_back(t);
            }
        }
    }

    if (mesh.triangles.empty()) {
        error = path + ": no contiene caras";
        return -1;
    }

    mesh.boundsMin = mesh.boundsMax = mesh.triangles[0].p[0];

    for (const Triangle& t : mesh.triangles) {
        for (const Vector3& p : t.p) {
            mesh.boundsMin = {std::min(mesh.boundsMin.x, p.x),
                              std::min(mesh.boundsMin.y, p.y),
                              std::min(mesh.boundsMin.z, p.z)};
            mesh.boundsMax = {std::max(mesh.boundsMax.x, p.x),
                              std::max(mesh.boundsMax.y, p.y),
                              std::max(mesh.boundsMax.z, p.z)};
        }
    }

    meshes.push_back(std::move(mesh));
    return static_cast<int>(meshes.size()) - 1;
}

}

namespace ASCIIEngine {

int Level::loadAnimation(const FileSystem& fs, const std::string& path, std::string& error) {
    for (size_t i = 0; i < animations.size(); ++i)
        if (animations[i].path == path)
            return static_cast<int>(i);

    std::string text;

    if (!fs.read(path, text)) {
        error = "no se pudo leer " + path;
        return -1;
    }

    Animation a;

    if (!a.parse(text, path, error))
        return -1;

    animations.push_back(std::move(a));
    return static_cast<int>(animations.size()) - 1;
}

bool Level::loadRig(const FileSystem& fs, FontLibrary& fonts, const std::string& meshPath,
                    const std::string& animPath, Rig& out, std::string& error) {
    out.mesh = loadMesh(fs, fonts, meshPath, error);

    if (out.mesh < 0)
        return false;

    out.anim = loadAnimation(fs, animPath, error);

    if (out.anim < 0)
        return false;

    const Mesh& mesh = meshes[out.mesh];
    const Animation& anim = animations[out.anim];
    out.partMap.assign(mesh.parts.size(), 0);

    for (size_t i = 0; i < mesh.parts.size(); ++i) {
        int part = anim.findPart(mesh.parts[i]);
        out.partMap[i] = part < 0 ? 0 : part;
    }

    return true;
}

int Level::findEnemyType(const std::string& name) const {
    for (size_t i = 0; i < enemyTypes.size(); ++i)
        if (enemyTypes[i].name == name)
            return static_cast<int>(i);

    return -1;
}

int Level::findWeapon(const std::string& name) const {
    for (size_t i = 0; i < weapons.size(); ++i)
        if (weapons[i].name == name)
            return static_cast<int>(i);

    return -1;
}

}
