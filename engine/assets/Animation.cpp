#include "Animation.hpp"

#include <algorithm>
#include <cmath>

#include "Text.hpp"

namespace ASCIIEngine {

namespace {

constexpr float DEG = 3.14159265f / 180.0f;

void evaluate(const AnimTrack& track, float t, float duration, bool loop, PartPose& out) {
    const auto& k = track.keys;

    if (k.empty()) {
        out = PartPose{};
        return;
    }

    if (k.size() == 1) {
        out = {k[0].rot, k[0].pos};
        return;
    }

    if (loop && duration > 0.0001f) {
        t = std::fmod(t, duration);

        if (t < 0)
            t += duration;
    } else {
        t = std::max(0.0f, std::min(t, duration));
    }

    const AnimKey* a = nullptr;
    const AnimKey* b = nullptr;
    float ta = 0, tb = 0;

    if (t < k.front().time) {
        if (!loop) {
            out = {k.front().rot, k.front().pos};
            return;
        }

        a = &k.back();
        b = &k.front();
        ta = a->time - duration;
        tb = b->time;
    } else {
        size_t i = 0;

        while (i + 1 < k.size() && k[i + 1].time <= t)
            ++i;

        a = &k[i];
        ta = a->time;

        if (i + 1 < k.size()) {
            b = &k[i + 1];
            tb = b->time;
        } else if (loop) {
            b = &k.front();
            tb = b->time + duration;
        } else {
            out = {a->rot, a->pos};
            return;
        }
    }

    float u = tb > ta ? (t - ta) / (tb - ta) : 1.0f;
    u = std::max(0.0f, std::min(1.0f, u));
    u = u * u * (3.0f - 2.0f * u);

    out.rot = a->rot + (b->rot - a->rot) * u;
    out.pos = a->pos + (b->pos - a->pos) * u;
}

}

int Animation::findPart(const std::string& name) const {
    for (size_t i = 0; i < parts.size(); ++i)
        if (parts[i] == name)
            return static_cast<int>(i);

    return -1;
}

int Animation::findClip(const std::string& name) const {
    for (size_t i = 0; i < clips.size(); ++i)
        if (clips[i].name == name)
            return static_cast<int>(i);

    return -1;
}

bool Animation::parse(const std::string& text, const std::string& name, std::string& error) {
    LineReader reader(text);
    std::vector<std::string> w;

    if (!reader.next(w) || w[0] != "AEANIM" || w.size() < 2 || w[1] != "1") {
        error = name + ": cabecera invalida (se espera 'AEANIM 1')";
        return false;
    }

    path = name;
    int clip = -1;

    auto fail = [&](const std::string& why) {
        error = name + ":" + std::to_string(reader.line()) + ": " + why;
        return false;
    };

    while (reader.next(w)) {
        if (w[0] == "part") {
            if (w.size() < 5)
                return fail("part nombre x y z [parent nombre]");

            if (findPart(w[1]) >= 0)
                return fail("parte repetida: " + w[1]);

            int parent = 0;

            if (w.size() >= 7 && w[5] == "parent") {
                parent = findPart(w[6]);

                if (parent < 0)
                    return fail("el padre debe declararse antes: " + w[6]);
            }

            parts.push_back(w[1]);
            pivots.push_back({toFloat(w, 2), toFloat(w, 3), toFloat(w, 4)});
            parents.push_back(parent);
        } else if (w[0] == "muzzle") {
            muzzle = {toFloat(w, 1), toFloat(w, 2), toFloat(w, 3)};
            hasMuzzle = true;
        } else if (w[0] == "clip") {
            if (w.size() < 4 || (w[2] != "loop" && w[2] != "once"))
                return fail("clip nombre loop|once duracion");

            AnimClip c;
            c.name = w[1];
            c.loop = w[2] == "loop";
            c.duration = std::max(0.05f, toFloat(w, 3, 1.0f));
            clips.push_back(c);
            clip = static_cast<int>(clips.size()) - 1;
        } else if (w[0] == "key") {
            if (clip < 0 || w.size() < 6)
                return fail("key tiempo parte rx ry rz [px py pz] (despues de un clip)");

            int part = findPart(w[2]);

            if (part < 0)
                return fail("parte desconocida: " + w[2]);

            AnimClip& c = clips[clip];
            c.tracks.resize(parts.size());

            AnimKey key;
            key.time = toFloat(w, 1);
            key.rot = {toFloat(w, 3), toFloat(w, 4), toFloat(w, 5)};

            if (w.size() >= 9)
                key.pos = {toFloat(w, 6), toFloat(w, 7), toFloat(w, 8)};

            c.tracks[part].keys.push_back(key);
        } else {
            return fail("orden desconocida: " + w[0]);
        }
    }

    for (AnimClip& c : clips) {
        c.tracks.resize(parts.size());

        for (AnimTrack& t : c.tracks)
            std::stable_sort(t.keys.begin(), t.keys.end(),
                             [](const AnimKey& a, const AnimKey& b) { return a.time < b.time; });
    }

    return true;
}

void Animation::rest(Pose& out) const {
    out.assign(parts.size(), PartPose{});
}

void Animation::sample(int clip, float time, Pose& out) const {
    out.assign(parts.size(), PartPose{});

    if (clip < 0 || clip >= static_cast<int>(clips.size()))
        return;

    const AnimClip& c = clips[clip];

    for (size_t i = 0; i < parts.size(); ++i)
        evaluate(c.tracks[i], time, c.duration, c.loop, out[i]);
}

void Animation::matrices(const Pose& pose, std::vector<Matrix4>& out) const {
    out.resize(parts.size());

    for (size_t i = 0; i < parts.size(); ++i) {
        const PartPose& p = pose[i];
        Matrix4 local =
            Matrix4::translation(pivots[i] + p.pos) *
            Matrix4::rotationY(p.rot.y * DEG) *
            Matrix4::rotationX(p.rot.x * DEG) *
            Matrix4::rotationZ(p.rot.z * DEG) *
            Matrix4::translation(-pivots[i]);

        out[i] = parents[i] >= 0 ? out[parents[i]] * local : local;
    }
}

void blendPose(const Pose& a, const Pose& b, float k, Pose& out) {
    if (a.size() != b.size()) {
        out = b;
        return;
    }

    out.resize(b.size());

    for (size_t i = 0; i < b.size(); ++i) {
        out[i].rot = a[i].rot + (b[i].rot - a[i].rot) * k;
        out[i].pos = a[i].pos + (b[i].pos - a[i].pos) * k;
    }
}

}
