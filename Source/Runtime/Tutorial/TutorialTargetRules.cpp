#include "TutorialTargetRules.h"

#include <cmath>

#include "../Common/VectorMath.h"

namespace Project_TD2_2::TutorialTargetRules {

using namespace VectorMath;

float WobbleAngle(float time, float degrees, float frequency, float damping) {
    if (time < 0.0f)
        return 0.0f;
    return degrees * kRadiansPerDegree * std::exp(-damping * time) * std::sin(kTau * frequency * time);
}

bool WobbleSettled(float time, float degrees, float damping) {
    return time >= 0.0f && degrees * std::exp(-damping * time) < 0.1f;
}

Vec3 WobbleAxis(Vec3 from, Vec3 target, Vec3 fallback) {
    const Vec3 away = Normalize(Vec3{target.x - from.x, 0.0f, target.z - from.z}, Vec3{});
    if (Length(away) < 0.5f)
        return fallback;
    // 上向きと奥への向きの外積：この軸のまわりの正の回転で、上の端が奥へ倒れる。
    return Cross(Vec3{0.0f, 1.0f, 0.0f}, away);
}

Quat Tilted(Quat base, Vec3 axis, float angle) {
    const float half = 0.5f * angle;
    const float s = std::sin(half);
    const Quat tilt{axis.x * s, axis.y * s, axis.z * s, std::cos(half)};
    return Multiply(tilt, base);
}

float HorizontalDistance(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }

} // namespace Project_TD2_2::TutorialTargetRules
