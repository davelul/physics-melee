#pragma once
// Math types for the whole game: raylib's Vector3/Quaternion with raymath operators.
// Simulation code may use the types from raylib.h but must never CALL raylib functions (it does not link raylib).
// raylib.h clashes with <windows.h>: any file that needs windows.h/enet.h must not include this header.
#include <cmath>
#include <cstdint>
#include <algorithm>
#include "raylib.h"
#include "raymath.h"

struct Xform {
    Vector3 pos{0, 0, 0};
    Quaternion rot{0, 0, 0, 1};
    Vector3 apply(Vector3 p) const { return Vector3Add(Vector3RotateByQuaternion(p, rot), pos); }
    Vector3 dir(Vector3 d) const { return Vector3RotateByQuaternion(d, rot); }
    Vector3 inv(Vector3 p) const { return Vector3RotateByQuaternion(Vector3Subtract(p, pos), QuaternionInvert(rot)); }
    Vector3 invDir(Vector3 d) const { return Vector3RotateByQuaternion(d, QuaternionInvert(rot)); }
    // this * child
    Xform mul(const Xform& c) const { return {apply(c.pos), QuaternionNormalize(QuaternionMultiply(rot, c.rot))}; }
    Xform inverse() const {
        Quaternion q = QuaternionInvert(rot);
        return {Vector3RotateByQuaternion(Vector3Negate(pos), q), q};
    }
};

inline float dot(Vector3 a, Vector3 b) { return Vector3DotProduct(a, b); }
inline Vector3 cross(Vector3 a, Vector3 b) { return Vector3CrossProduct(a, b); }
inline float length(Vector3 a) { return Vector3Length(a); }
inline Vector3 normalize(Vector3 a, Vector3 fallback = {0, 1, 0}) {
    float l = Vector3Length(a);
    return l > 1e-8f ? Vector3Scale(a, 1.0f / l) : fallback;
}
inline Vector3 lerp(Vector3 a, Vector3 b, float t) { return Vector3Lerp(a, b, t); }
inline float saturate(float x) { return std::clamp(x, 0.0f, 1.0f); }
inline float wrapAngle(float a) {
    while (a > PI) a -= 2 * PI;
    while (a < -PI) a += 2 * PI;
    return a;
}
// Rotation whose local +Y maps to `up` and whose local +X lies as close as possible to `side`.
Quaternion quatFromUpSide(Vector3 up, Vector3 side);
inline Quaternion quatYaw(float yaw) { return QuaternionFromAxisAngle({0, 1, 0}, yaw); }
// World convention: Y up, yaw 0 faces +Z, positive yaw turns toward +X. Right-hand side is -X at yaw 0.
inline Vector3 yawForward(float yaw) { return {sinf(yaw), 0, cosf(yaw)}; }
inline Vector3 yawRight(float yaw) { return {-cosf(yaw), 0, sinf(yaw)}; }

// Small deterministic RNG (same results on every platform).
struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed = 1) : s(seed * 0x9E3779B97F4A7C15ull + 0x1234567) {}
    uint32_t next() {
        s += 0x9E3779B97F4A7C15ull;
        uint64_t z = s;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return (uint32_t)((z ^ (z >> 31)) >> 16);
    }
    float f() { return (next() & 0xFFFFFF) / 16777216.0f; }
    float range(float a, float b) { return a + (b - a) * f(); }
    int i(int n) { return n > 0 ? (int)(next() % (uint32_t)n) : 0; }  // 0..n-1
    bool chance(float p) { return f() < p; }
    Vector3 unit() {
        float z = range(-1, 1), a = range(0, 2 * PI), r = sqrtf(std::max(0.0f, 1 - z * z));
        return {r * cosf(a), z, r * sinf(a)};
    }
};
