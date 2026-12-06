#pragma once

#include <cmath>

namespace ASCIIEngine {

struct Vector3 {
    float x, y, z;

    Vector3() : x(0), y(0), z(0) {}

    Vector3(float x, float y, float z)
        : x(x), y(y), z(z) {}

    Vector3 operator+(const Vector3& v) const {
        return {x + v.x, y + v.y, z + v.z};
    }

    Vector3 operator-(const Vector3& v) const {
        return {x - v.x, y - v.y, z - v.z};
    }

    Vector3 operator-() const {
        return {-x, -y, -z};
    }

    Vector3 operator*(float s) const {
        return {x * s, y * s, z * s};
    }

    Vector3& operator+=(const Vector3& v) {
        x += v.x; y += v.y; z += v.z;
        return *this;
    }

    Vector3& operator-=(const Vector3& v) {
        x -= v.x; y -= v.y; z -= v.z;
        return *this;
    }

    // Producto componente a componente (util para colores).
    Vector3 mul(const Vector3& v) const {
        return {x * v.x, y * v.y, z * v.z};
    }

    float length() const {
        return std::sqrt(x*x + y*y + z*z);
    }

    Vector3 normalized() const {
        float len = length();

        if (len == 0)
            return {};

        return {x / len, y / len, z / len};
    }

    static float dot(const Vector3& a, const Vector3& b) {
        return a.x*b.x + a.y*b.y + a.z*b.z;
    }

    static Vector3 cross(const Vector3& a, const Vector3& b) {
        return {
            a.y*b.z - a.z*b.y,
            a.z*b.x - a.x*b.z,
            a.x*b.y - a.y*b.x
        };
    }
};

}
