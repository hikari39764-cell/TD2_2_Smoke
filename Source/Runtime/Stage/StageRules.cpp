#include "StageRules.h"

#include <cmath>

#include "../Common/VectorMath.h"

namespace Project_TD2_2::StageRules {

using namespace VectorMath;

bool IsInsideBox(const HIKARI::GameProjectTransform& box, HIKARI::GameProjectFloat3 point) {
    const Vec3 local = Rotate(Conjugate(box.rotation), Difference(point, box.position));
    return std::abs(local.x) <= 0.5f * std::abs(box.scale.x) && std::abs(local.y) <= 0.5f * std::abs(box.scale.y) &&
           std::abs(local.z) <= 0.5f * std::abs(box.scale.z);
}

float CoverAmount(float coverTime, float coverSeconds) {
    if (coverSeconds <= 0.0f)
        return 1.0f;
    return Smoothstep(Clamp01(coverTime / coverSeconds));
}

} // namespace Project_TD2_2::StageRules
