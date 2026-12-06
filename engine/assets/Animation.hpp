#pragma once

#include <string>
#include <vector>

#include "../math/Matrix4.hpp"

namespace ASCIIEngine {

struct AnimKey {
    float time = 0;
    Vector3 rot;   // grados (X, Y, Z)
    Vector3 pos;   // metros, desplazamiento respecto al reposo
};

struct AnimTrack {
    std::vector<AnimKey> keys;
};

struct AnimClip {
    std::string name;
    bool loop = false;
    float duration = 1.0f;
    std::vector<AnimTrack> tracks;   // una por parte
};

struct PartPose {
    Vector3 rot;
    Vector3 pos;
};

using Pose = std::vector<PartPose>;

// Animacion por partes rigidas (las partes son los objetos "o" del .obj).
// La parte 0 siempre es "root" y mueve el modelo entero.
class Animation {
public:
    std::string path;
    std::vector<std::string> parts{"root"};
    std::vector<Vector3> pivots{Vector3()};
    std::vector<int> parents{-1};
    std::vector<AnimClip> clips;
    Vector3 muzzle;
    bool hasMuzzle = false;

    bool parse(const std::string& text, const std::string& name, std::string& error);

    int findPart(const std::string& name) const;
    int findClip(const std::string& name) const;
    float clipDuration(int clip, float fallback) const {
        return clip >= 0 ? clips[clip].duration : fallback;
    }

    void rest(Pose& out) const;
    void sample(int clip, float time, Pose& out) const;
    void matrices(const Pose& pose, std::vector<Matrix4>& out) const;
};

// out = a + (b - a) * k
void blendPose(const Pose& a, const Pose& b, float k, Pose& out);

}
