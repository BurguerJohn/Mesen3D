#pragma once
#include "math.h"
#include <limits>
#include <stdexcept>
#include <vector>

namespace m3d {
struct Row {
    math::Vec3 xyz;
    float w = 0;
};
struct JointMatrix {
    Row x, y, z;
    explicit JointMatrix(const math::LocalTransform& m = {})
        : x{{m.x.x, m.y.x, m.z.x}, m.p.x}, y{{m.x.y, m.y.y, m.z.y}, m.p.y}, z{{m.x.z, m.y.z, m.z.z}, m.p.z} {}
    math::Vec3 point(math::Vec3 local) const {
        return {math::dot(x.xyz, local) + x.w, math::dot(y.xyz, local) + y.w, math::dot(z.xyz, local) + z.w};
    }
};
static_assert(sizeof(JointMatrix) == 48);

struct JointRange {
    uint32_t base, count;
};

// Local joint zero is the identity in every draw. Only integer offsets
// survive vector reallocations. A whole frame is uploaded in one transfer.
class JointStream {
    std::vector<JointMatrix> matrices;

  public:
    void clear() {
        matrices.clear();
    }
    JointRange append(uint32_t count, const JointMatrix& rest = JointMatrix{}) {
        constexpr auto maxMatrices = std::numeric_limits<uint32_t>::max() / sizeof(JointMatrix);
        if (!count || count > maxMatrices - matrices.size())
            throw std::length_error("Joint stream overflow");
        JointRange result{uint32_t(matrices.size()), count};
        matrices.resize(matrices.size() + count, rest);
        matrices[result.base] = JointMatrix{};
        return result;
    }
    JointMatrix& at(JointRange range, unsigned local) {
        if (local >= range.count)
            throw std::out_of_range("Joint outside draw range");
        return matrices.at(size_t(range.base) + local);
    }
    const std::vector<JointMatrix>& data() const {
        return matrices;
    }
};
} // namespace m3d
