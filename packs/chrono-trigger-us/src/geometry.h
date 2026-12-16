#pragma once
#include <cstring>
#include <m3d/joints.h>
#include "rooms.h"
#include "instance_flags.h"
using m3d::Row;
using V = m3d::math::Vec3;
using Mat = m3d::math::LocalTransform;
using m3d::math::cross;
using m3d::math::dot;
using m3d::math::lerp;
using m3d::math::mix;
using m3d::math::transform;
using m3d::math::unit;
constexpr float deg = m3d::math::RAD;
inline float sat(float value) {
    return m3d::math::saturate(value);
}
inline V mapPos(float x, float y, float height = 0) {
    return {x - 128, (112 - y) / .65f, height};
}
inline Mat joint(V pivot, V r = {}, V delta = {}, V scale = {1, 1, 1}) {
    Mat a = transform(pivot + delta, r, scale);
    a.p = a.p - a.dir(pivot);
    return a;
}
inline Mat hide() {
    return transform({0, 0, -900}, {}, {.00001f, .00001f, .00001f});
}
// Only scene-wide values live in b0. AO, the quilt and contact shadows
// have their own fields so they can never alias an actor's local bones.
struct WorldUniforms {
    Row side, up, eye, lightU, lightV, sun;
    float span, age;
    uint32_t effects;
    float day;
    float width, height, factor, shadowSize;
    Row lamps[4]{};
    Row aoOrigin{}, aoScale{};
    Row contacts[7]{};
    float quilt{}, padding[3]{};
};
static_assert(sizeof(WorldUniforms) == 352);

struct Instance {
    const char* mesh;
    m3d::JointRange joints;
    uint32_t flags = 0;
};
struct Constants : WorldUniforms {
    // One byte per local index in MSH3. The stream as a whole is dynamic.
    static constexpr unsigned meshJoints = 256;
    const Room* descriptor = nullptr;
    m3d::JointStream joints;
    vector<Instance> instances;
    m3d::JointRange current{};
    // Optional flattened view exclusively for the public Blender export.
    m3d::JointMatrix* study = nullptr;
    void begin(const Room& room) {
        static_cast<WorldUniforms&>(*this) = {};
        descriptor = &room;
        effects = room.effects;
        instances.clear();
        joints.clear();
        if (study) {
            if (room.outdoor()) {
                fill_n(study, meshJoints, m3d::JointMatrix(hide()));
                study[0] = m3d::JointMatrix{};
            } else
                fill_n(study, 64, m3d::JointMatrix{});
        }
        current = instance(room.mesh, CT_STAGE);
    }
    m3d::JointRange instance(const char* name, uint32_t flags = 0) {
        auto range = joints.append(meshJoints, m3d::JointMatrix(descriptor->outdoor() ? hide() : Mat{}));
        instances.push_back({name, range, flags});
        return range;
    }
    void put(unsigned index, const Mat& matrix) {
        auto& destination = joints.at(current, index);
        destination = m3d::JointMatrix(matrix);
        if (study)
            study[index] = destination;
    }
    void contact(unsigned id, V at, unsigned legacy) {
        contacts[id] = {at, 0};
        if (study) {
            Mat pose = at.z <= -899 ? hide() : Mat{};
            pose.p = at;
            study[legacy] = m3d::JointMatrix(pose);
        }
    }
    void camera(float yaw, float pitch, V target, float size) {
        span = size;
        V f = {sinf(yaw * deg) * cosf(pitch * deg), -cosf(yaw * deg) * cosf(pitch * deg), sinf(pitch * deg)};
        V x = {cosf(yaw * deg), sinf(yaw * deg), 0};
        V y = cross(f, x);
        side = {x, dot(x, target)};
        up = {y, dot(y, target)};
        eye = {f, dot(f, target)};
        V l = unit(descriptor->sun);
        V u = unit(cross({0, 0, 1}, l));
        sun = {l, 360};
        lightU = {u, 0};
        lightV = {cross(l, u), 0};
    }
};
inline filesystem::path asset(const string& s) {
    static const auto root = m3d::Environment::root();
    bool edit =
        m3d::Environment::integer("M3D_CUSTOM_MESH") != 0 && filesystem::path(s).extension() == ".mesh";
    // --edited was originally a three-file household override. Other
    // room and actor meshes are optional and follow the same lookup rule.
    if (edit && s != "bedroom.mesh" && s != "living-room.mesh" && s != "actors.mesh" &&
        !filesystem::exists(root / "overrides" / s))
        edit = false;
    return root / (edit ? "overrides" : "assets") / s;
}
inline void require(bool b, const string& msg) {
    if (!b)
        throw runtime_error(msg);
}
inline vector<uint8_t> readAsset(const string& path) {
    return m3d::readFile(asset(path));
}
