#pragma once

#include <cmath>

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
};

}
