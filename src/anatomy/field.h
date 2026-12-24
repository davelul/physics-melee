#pragma once
// C++ side of render/shaders/anatomy.glsl: the few GLSL types and functions that file uses, then the file itself.
#include <algorithm>
#include <cmath>
#include "core/vec.h"
#if defined(_MSC_VER)
#define ANAT_FN __forceinline
#elif defined(__GNUC__)
#define ANAT_FN inline
#endif
#define ANAT_CPP
#define ANAT_OUT(T) T&
#define ANAT_IN(T) const T&

namespace field {
struct vec2 { float x, y; constexpr vec2(float a = 0, float b = 0) : x(a), y(b) {} };
struct vec3 {
    float x, y, z;
    constexpr vec3(float a = 0, float b = 0, float c = 0) : x(a), y(b), z(c) {}
    explicit constexpr vec3(const Vector3& v) : x(v.x), y(v.y), z(v.z) {}
    Vector3 rl() const { return {x, y, z}; }
};
struct vec4 { float x = 0, y = 0, z = 0, w = 0; };
inline vec2 operator+(vec2 a, vec2 b) { return {a.x + b.x, a.y + b.y}; }
inline vec2 operator*(vec2 a, float s) { return {a.x * s, a.y * s}; }
inline vec3 operator+(vec3 a, vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline vec3 operator-(vec3 a, vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline vec3 operator*(vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline vec3 operator/(vec3 a, vec3 b) { return {a.x / b.x, a.y / b.y, a.z / b.z}; }
inline float dot(vec3 a, vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float length(vec3 a) { return std::sqrt(dot(a, a)); }
inline float length(vec2 a) { return std::sqrt(a.x * a.x + a.y * a.y); }
// plain comparisons, so that compilers use min/max instructions (std::fmin has NaN rules)
inline float min(float a, float b) { return a < b ? a : b; }
inline float max(float a, float b) { return a > b ? a : b; }
inline float clamp(float x, float a, float b) { return min(max(x, a), b); }
inline float abs(float x) { return std::fabs(x); }
inline float sqrt(float x) { return std::sqrt(x); }
inline float sin(float x) { return std::sin(x); }
inline float cos(float x) { return std::cos(x); }
inline float atan(float y, float x) { return std::atan2(y, x); }
#if defined(__SSE4_1__) || defined(__aarch64__)
inline float floor(float x) { return std::floor(x); }
#else
inline float floor(float x) { float t = (float)(int)x; return t > x ? t - 1 : t; }   // std::floor is a call without SSE4.1
#endif
inline float fract(float x) { return x - floor(x); }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline vec3 mix(vec3 a, vec3 b, float t) { return a + (b - a) * t; }

#include "render/shaders/anatomy.glsl"
}  // namespace field

#undef ANAT_CPP
#undef ANAT_FN
#undef ANAT_OUT
#undef ANAT_IN
