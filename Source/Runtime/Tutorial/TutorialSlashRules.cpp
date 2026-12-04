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

SpinPose WindupPose(float t, const WindupShape& shape) {
    t = Clamp01(t);
    const float share = std::clamp(shape.anticipateShare, 0.0f, 0.95f);
    const float backTilt = -0.3f * shape.tiltDegrees;
    SpinPose pose{};
    if (share > 0.0f && t < share) {
        const float e = Smoothstep(t / share);
        pose.turns = -shape.counterTurns * e;
        pose.tiltDegrees = backTilt * e;
        pose.stretch = -shape.squash * e;
        return pose;
    }
    const float u = share < 1.0f ? Clamp01((t - share) / (1.0f - share)) : 1.0f;
    const float e = Smoothstep(u);
    pose.turns = Lerp(-shape.counterTurns, shape.turns, e);
    pose.tiltDegrees = Lerp(backTilt, 0.0f, e) + shape.tiltDegrees * std::sin(kPi * u);
    pose.stretch = Lerp(-shape.squash, shape.stretch, e);
    return pose;
}

SpinPose RecoverPose(float seconds, float recoverSeconds, float bounces, float stretch) {
    SpinPose pose{};
    if (recoverSeconds <= 0.0f || seconds >= recoverSeconds)
        return pose;
    const float t = std::max(0.0f, seconds) / recoverSeconds;
    // 終わりで 1% ほどまで減る揺れ。
    pose.stretch = stretch * std::exp(-4.6f * t) * std::cos(kTau * std::max(0.0f, bounces) * t);
    return pose;
}

HIKARI::GameProjectFloat3 StretchScale(float stretch) {
    const float y = std::max(0.1f, 1.0f + stretch);
    const float side = 1.0f / std::sqrt(y);
    return {side, y, side};
}

} // namespace Project_TD2_2::TutorialSlashRules
