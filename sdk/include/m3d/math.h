#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace m3d::math {
constexpr float PI = 3.141592654f, TAU = 2 * PI, RAD = PI / 180.f;
inline float clamp(float v, float a = 0, float b = 1) {
    return std::max(a, std::min(v, b));
}
inline float smoothstep(float t) {
    t = clamp(t);
    return t * t * (3 - 2 * t);
}
inline float mix(float a, float b, float t) {
    return a + (b - a) * t;
}
inline float sq(float x) {
    return x * x;
}
inline float frac(float x) {
    return x - std::floor(x);
}

struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3 operator+(Vec3 b) const {
        return {x + b.x, y + b.y, z + b.z};
    }
    Vec3 operator-(Vec3 b) const {
        return {x - b.x, y - b.y, z - b.z};
    }
    Vec3 operator*(float f) const {
        return {x * f, y * f, z * f};
    }
    float len() const {
        return sqrtf(x * x + y * y + z * z);
    }
    Vec3 unit() const {
        return *this * (1 / std::max(.00001f, len()));
    }
};
inline Vec3 mix(Vec3 a, Vec3 b, float t) {
    return a + (b - a) * t;
}
inline Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - b.y * a.z, a.z * b.x - b.z * a.x, a.x * b.y - b.x * a.y};
}
inline float dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline Vec3 curve(Vec3 a, Vec3 b, Vec3 c, Vec3 d, float t) {
    const float u = 1 - t;
    return a * (u * u * u) + b * (3 * t * u * u) + c * (3 * t * t * u) + d * (t * t * t);
}

// With /fp:fast the order of translation changes rounding during chained
// transforms. Keep each solver's established order for pixel parity.
template <bool TranslationFirst> struct Affine {
    Vec3 x = {1, 0, 0}, y = {0, 1, 0}, z = {0, 0, 1}, p = {};
    Vec3 dir(Vec3 v) const {
        return x * v.x + y * v.y + z * v.z;
    }
    Vec3 point(Vec3 v) const {
        if constexpr (TranslationFirst)
            return p + dir(v);
        else
            return dir(v) + p;
    }
    Affine operator*(const Affine& b) const {
        return {dir(b.x), dir(b.y), dir(b.z), point(b.p)};
    }
    Vec3 pt(Vec3 value) const {
        return dir(value) + p;
    }
    Affine at(Vec3 q) const {
        return {x, y, z, q};
    }
};
using Transform = Affine<true>;
using LocalTransform = Affine<false>;
inline Transform translate(Vec3 p) {
    return Transform{}.at(p);
}
inline Transform translate(float x, float y, float z) {
    return translate({x, y, z});
}
inline Transform scale(float x, float y, float z) {
    return {{x, 0, 0}, {0, y, 0}, {0, 0, z}};
}
inline Transform scale(float s) {
    return scale(s, s, s);
}
inline Transform rotateX(float a) {
    float c = cosf(a * RAD), s = sinf(a * RAD);
    return {{1, 0, 0}, {0, c, s}, {0, -s, c}};
}
inline Transform rotateY(float a) {
    float c = cosf(a * RAD), s = sinf(a * RAD);
    return {{c, 0, -s}, {0, 1, 0}, {s, 0, c}};
}
inline Transform rotateZ(float a) {
    float c = cosf(a * RAD), s = sinf(a * RAD);
    return {{c, s, 0}, {-s, c, 0}, {0, 0, 1}};
}

inline Vec3 unit(Vec3 value) {
    return value * (1.f / sqrtf(std::max(1.e-10f, dot(value, value))));
}
inline float saturate(float value) {
    return std::clamp(value, 0.f, 1.f);
}
inline float smooth(float low, float high, float value) {
    float factor = saturate((value - low) / (high - low));
    return factor * factor * (3.f - 2.f * factor);
}
inline Vec3 lerp(Vec3 start, Vec3 end, float t) {
    return start + (end - start) * t;
}
// In a legacy /fp:fast rig the SIMD and scalar trigonometry paths can
// round differently. Keep the rotation visible to the caller where needed.
#ifdef _MSC_VER
#define M3D_FORCE_INLINE __forceinline
#else
#define M3D_FORCE_INLINE inline
#endif
inline LocalTransform transform(Vec3 pos, Vec3 r = {}, Vec3 scale = {1, 1, 1}) {
    float sx = sinf(r.x * RAD), cx = cosf(r.x * RAD), sy = sinf(r.y * RAD), cy = cosf(r.y * RAD),
          sz = sinf(r.z * RAD), cz = cosf(r.z * RAD);
    return {Vec3{cy * cz, cy * sz, -sy} * scale.x,
            Vec3{sx * sy * cz - cx * sz, sx * sy * sz + cx * cz, sx * cy} * scale.y,
            Vec3{cx * sy * cz + sx * sz, cx * sy * sz - sx * cz, cx * cy} * scale.z, pos};
}
M3D_FORCE_INLINE LocalTransform rotateAt(Vec3 pivot, Vec3 angles) {
    const float sx = sinf(angles.x * RAD), cx = cosf(angles.x * RAD);
    const float sy = sinf(angles.y * RAD), cy = cosf(angles.y * RAD);
    const float sz = sinf(angles.z * RAD), cz = cosf(angles.z * RAD);
    LocalTransform orientation{{cy * cz, cy * sz, -sy},
                               {sx * sy * cz - cx * sz, sx * sy * sz + cx * cz, sx * cy},
                               {cx * sy * cz + sx * sz, cx * sy * sz - sx * cz, cx * cy}};
    orientation.p = pivot - orientation.dir(pivot);
    return orientation;
}
#undef M3D_FORCE_INLINE
} // namespace m3d::math
