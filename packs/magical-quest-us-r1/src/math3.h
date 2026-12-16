#pragma once
#include <m3d/math.h>
namespace mq {
using V = m3d::math::Vec3;
using M = m3d::math::Transform;
using m3d::math::clamp;
using m3d::math::cross;
using m3d::math::curve;
using m3d::math::dot;
using m3d::math::frac;
using m3d::math::mix;
using m3d::math::PI;
using m3d::math::RAD;
using m3d::math::sq;
using m3d::math::TAU;

inline float smooth(float value) {
    return m3d::math::smoothstep(value);
}
// Short notation for composition in pose tracks.
inline M T(V position) {
    return m3d::math::translate(position);
}
inline M T(float x, float y, float z) {
    return m3d::math::translate(x, y, z);
}
inline M S(float x, float y, float z) {
    return m3d::math::scale(x, y, z);
}
inline M S(float value) {
    return m3d::math::scale(value);
}
inline M rx(float degrees) {
    return m3d::math::rotateX(degrees);
}
inline M ry(float degrees) {
    return m3d::math::rotateY(degrees);
}
inline M rz(float degrees) {
    return m3d::math::rotateZ(degrees);
}
inline void sweep(M* out, int n, V a, V b, V c, V d, V side = {0, 1, 0}) {
    for (int i = 0; i <= n; ++i) {
        float u = float(i) / n;
        V z = ((b - a) * sq(1 - u) + (c - b) * (2 * u * (1 - u)) + (d - c) * sq(u)).unit();
        if (fabsf(dot(side, z)) > .996f)
            side = fabsf(z.x) < .95f ? V{1, 0, 0} : V{0, 0, 1};
        V x = cross(side, z).unit();
        side = cross(z, x);
        out[i] = {x, side, z, curve(a, b, c, d, u) - z * float(i)};
    }
}
} // namespace mq
