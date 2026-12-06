#pragma once

#include <cmath>

#include "Vector3.hpp"

namespace ASCIIEngine {

struct Matrix4 {
    float m[16] = {};

    static Matrix4 identity() {
        Matrix4 result;

        result.m[0] = 1.0f;
        result.m[5] = 1.0f;
        result.m[10] = 1.0f;
        result.m[15] = 1.0f;

        return result;
    }

    static Matrix4 perspective(
        float fov,
        float aspect,
        float nearPlane,
        float farPlane)
    {
        Matrix4 result;

        float f = 1.0f / std::tan(fov * 0.5f);

        result.m[0] = f / aspect;
        result.m[5] = f;

        result.m[10] =
            (farPlane + nearPlane) /
            (nearPlane - farPlane);

        result.m[11] = -1.0f;

        result.m[14] =
            (2.0f * farPlane * nearPlane) /
            (nearPlane - farPlane);

        return result;
    }

    // Column-major: m[columna * 4 + fila].
    Matrix4 operator*(const Matrix4& o) const {
        Matrix4 r;

        for (int c = 0; c < 4; ++c)
            for (int row = 0; row < 4; ++row)
                for (int k = 0; k < 4; ++k)
                    r.m[c * 4 + row] += m[k * 4 + row] * o.m[c * 4 + k];

        return r;
    }

    static Matrix4 translation(const Vector3& t) {
        Matrix4 r = identity();
        r.m[12] = t.x;
        r.m[13] = t.y;
        r.m[14] = t.z;
        return r;
    }

    static Matrix4 scale(float s) {
        Matrix4 r = identity();
        r.m[0] = r.m[5] = r.m[10] = s;
        return r;
    }

    static Matrix4 rotationX(float a) {
        Matrix4 r = identity();
        float c = std::cos(a), s = std::sin(a);
        r.m[5] = c;
        r.m[6] = s;
        r.m[9] = -s;
        r.m[10] = c;
        return r;
    }

    static Matrix4 rotationY(float a) {
        Matrix4 r = identity();
        float c = std::cos(a), s = std::sin(a);
        r.m[0] = c;
        r.m[2] = -s;
        r.m[8] = s;
        r.m[10] = c;
        return r;
    }

    static Matrix4 rotationZ(float a) {
        Matrix4 r = identity();
        float c = std::cos(a), s = std::sin(a);
        r.m[0] = c;
        r.m[1] = s;
        r.m[4] = -s;
        r.m[5] = c;
        return r;
    }

    // Transforma un punto (w = 1). Solo para matrices afines.
    Vector3 transformPoint(const Vector3& p) const {
        return {
            m[0] * p.x + m[4] * p.y + m[8]  * p.z + m[12],
            m[1] * p.x + m[5] * p.y + m[9]  * p.z + m[13],
            m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]
        };
    }
};

}
