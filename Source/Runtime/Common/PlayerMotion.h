#pragma once

#include <algorithm>
#include <cmath>

#include "VectorMath.h"

// 歩き（PlayerSystem）と筋斗雲の飛行（CloudMountRules・CloudMountSystem）で共有する、向きと進みの小さな計算。
namespace Project_TD2_2::PlayerMotion {

using Vec3 = VectorMath::Vec3;

// 向き・飛ぶ向きを変える入力として扱う最小の倒し量。スティックの遊びで向きが震えないようにする。
inline constexpr float kMoveInputDeadZone = 0.1f;

// 進み progress（0〜1 の外は抑える）に対する ease-out の割合 1 − (1 − progress)^power。1 は等速、
// 大きいほど出だしが速い。
inline float EaseOutPower(float progress, float power) {
    return 1.0f - std::pow(1.0f - std::clamp(progress, 0.0f, 1.0f), power);
}

// 水平の向き facing を、wanted（水平）の向きへ近い方回りに最大 maxRadians だけ回した向き。
inline Vec3 TurnFacing(Vec3 facing, Vec3 wanted, float maxRadians) {
    const float current = std::atan2(facing.x, facing.z);
    const float target = std::atan2(wanted.x, wanted.z);
    const float yaw = current + std::clamp(std::remainder(target - current, VectorMath::kTau), -maxRadians, maxRadians);
    return {std::sin(yaw), 0.0f, std::cos(yaw)};
}

// 体を水平の向き facing（+Z が 0）へ向ける、y 軸まわりの回転。
inline VectorMath::Quat YawRotation(Vec3 facing) {
    const float halfYaw = std::atan2(facing.x, facing.z) * 0.5f;
    return {0.0f, std::sin(halfYaw), 0.0f, std::cos(halfYaw)};
}

} // namespace Project_TD2_2::PlayerMotion
