#include "TutorialSlashRules.h"

#include <algorithm>
#include <cmath>

#include "../Boss/BossMath.h"
#include "../Common/VectorMath.h"

namespace Project_TD2_2::TutorialSlashRules {

using namespace VectorMath;

Vec3 ClosestOnBlade(Vec3 position, Vec3 across, float width, Vec3 point) {
    const float half = 0.5f * width;
    const float along = std::clamp(Dot(Difference(point, position), across), -half, half);
    return Add(position, Scale(across, along));
}

bool TouchesBody(Vec3 position, Vec3 across, float width, float thickness, Vec3 player, float low, float high,
                 float radius) {
    const Vec3 half = Scale(across, 0.5f * width);
    const float distance = BossMath::SegmentDistance(Difference(position, half), Add(position, half),
                                                     Add(player, {0.0f, low, 0.0f}), Add(player, {0.0f, high, 0.0f}));
    return distance < 0.5f * thickness + radius;
}

bool CanCatch(Vec3 mouth, Vec3 aim, Vec3 closest, float range, float angleDegrees, float near) {
    const Vec3 offset = Difference(closest, mouth);
    const float distance = Length(offset);
    if (distance <= near)
        return true;
    if (distance > range)
        return false;
    const float cosine = Dot(Scale(offset, 1.0f / distance), Normalize(aim, Vec3{0.0f, 0.0f, 1.0f}));
    return cosine >= std::cos(angleDegrees * kRadiansPerDegree);
}

Vec3 PullPosition(Vec3 from, Vec3 mouth, float t) {
    const float eased = Clamp01(t) * Clamp01(t);
    return Lerp(from, mouth, eased);
}

float ClampedDamage(float health, float maxHealth, float damage, float minShare) {
    return std::clamp(health - maxHealth * minShare, 0.0f, std::max(0.0f, damage));
}

Vec3 FlatDirection(Vec3 from, Vec3 to, Vec3 fallback) {
    return Normalize(Vec3{to.x - from.x, 0.0f, to.z - from.z}, fallback);
}

float EdgeOnFace(float angleDegrees, float hideDegrees, float fullDegrees) {
    const float full = std::max(hideDegrees + 0.01f, fullDegrees);
    return Smoothstep((angleDegrees - hideDegrees) / (full - hideDegrees));
}

} // namespace Project_TD2_2::TutorialSlashRules
