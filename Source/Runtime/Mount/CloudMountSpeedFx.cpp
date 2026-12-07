#include "CloudMountSpeedFx.h"

#include <algorithm>
#include <cmath>

#include "HIKARI/Project/ActionViews.h"
#include "../Common/VectorMath.h"

namespace Project_TD2_2 {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;

// これより弱い強さは 0 にする（ならしの尾を切り、効果を出さない＝止まっている時は一切掛からない）。強さ 0.01 の
// ぼかしは画面の隅でも 1 画素に届かない。
constexpr float kOffStrength = 0.01f;
// カメラの後ろへ向かう時に強さを弱める幅：進む向きとカメラの前の cos が 0（真横）で弱めず、−この値で 0。
// 後ろへ飛ぶ時は流れが画面の内へ向かうので、外へ流す効果は掛けない。
constexpr float kBackwardFadeCos = 0.5f;
// 進む向きの前の成分がこれより小さい時は、写した点が遠すぎるので限度の所へ置く。
constexpr float kMinimumForward = 1.0e-3f;
// 体を画面へ写す時の、カメラからの奥行きの下限 (m)。
constexpr float kMinimumDepth = 0.05f;
// 効果資産 FlightSpeed.hposteffect の、コードが毎フレーム送る値の置き場所（資産の params と同じ slot・channel）。
// slot 0：x 強さ・y と z 流れの中心（UV）。slot 1：x と y 体を守る楕円の中心（UV）・z 半径（画面の高さを 1）・w 有効。
// ほかの slot は資産（プロファイル）の値のまま（channel の印 0 は資産の値を残す）。
constexpr uint32_t kFrameSlot = 0u;
constexpr uint32_t kFrameMask = 1u | 2u | 4u;
constexpr uint32_t kGuardSlot = 1u;
constexpr uint32_t kGuardMask = 1u | 2u | 4u | 8u;

using CloudMountLimits::kMinimumSpan;
using VectorMath::Approach;
using VectorMath::Clamp01;
using VectorMath::Dot;
using VectorMath::Lerp;

} // namespace

float CloudMountSpeedFx::TargetStrength(const CloudMount& mount) {
    if (mount.state == CloudMountState::None)
        return 0.0f;
    const float speed = std::max(mount.flight.speed, 0.0f);
    const float cruise = std::max(mount.cruiseSpeed, kMinimumSpan);
    const float boost = std::max(mount.boostSpeed, cruise);
    const float diveMax = std::max(mount.diveMaxSpeed, boost);
    const float start = std::clamp(mount.speedFxStartSpeed, 0.0f, cruise);
    // 速さの曲線：speedFxStartSpeed まで 0 → 巡航の速さで speedFxCruise（なめらかに立ち上がる）→ ブーストの速さで
    // speedFxBoost → 急降下の上限の速さで speedFxDive（間は線形）。
    float curve = 0.0f;
    if (speed <= cruise)
        curve = mount.speedFxCruise * VectorMath::Smoothstep((speed - start) / std::max(cruise - start, kMinimumSpan));
    else if (speed <= boost)
        curve =
            Lerp(mount.speedFxCruise, mount.speedFxBoost, (speed - cruise) / std::max(boost - cruise, kMinimumSpan));
    else
        curve = Lerp(mount.speedFxBoost, mount.speedFxDive,
                     Clamp01((speed - boost) / std::max(diveMax - boost, kMinimumSpan)));
    // ブースト中と急降下の度合いは、速さが巡航へ届く前から強める（止まって押しているだけの時は掛けない）。
    const float moving = Clamp01(speed / cruise);
    const float boosting = mount.flight.boosting ? mount.speedFxBoost * moving : 0.0f;
    const float diving = mount.speedFxDive * Clamp01(mount.flight.dive) * moving;
    return std::max({curve, boosting, diving, 0.0f});
}

float CloudMountSpeedFx::StepStrength(CloudMount& mount, float dt) {
    const float target = TargetStrength(mount);
    const float seconds = target > mount.speedFxStrength ? mount.speedFxRiseSeconds : mount.speedFxFallSeconds;
    mount.speedFxStrength = std::max(0.0f, Approach(mount.speedFxStrength, target, seconds, dt));
    if (target <= 0.0f && mount.speedFxStrength < kOffStrength)
        mount.speedFxStrength = 0.0f;
    const float strength = std::min(Clamp01(mount.speedFxStrength), Clamp01(mount.speedFxLimit));
    return strength < kOffStrength ? 0.0f : strength;
}

float CloudMountSpeedFx::HeadingOnScreen(const CloudMount& mount, const CloudMountSpeedFxView& view, Vec3 direction,
                                         float& outU, float& outV) {
    return HeadingOnScreen(mount.speedFxCenterLimit, view, direction, outU, outV);
}

float CloudMountSpeedFx::HeadingOnScreen(float centerLimit, const CloudMountSpeedFxView& view, Vec3 direction,
                                         float& outU, float& outV) {
    const float x = Dot(direction, view.right) / std::max(view.tanHalfFov * view.aspect, kMinimumSpan);
    const float y = Dot(direction, view.up) / std::max(view.tanHalfFov, kMinimumSpan);
    const float z = Dot(direction, view.forward);
    const float limit = std::max(centerLimit, 0.0f);
    const float planar = std::hypot(x, y);
    float ndcX = 0.0f;
    float ndcY = 0.0f;
    if (z > kMinimumForward && planar <= limit * z) {
        ndcX = x / z;
        ndcY = y / z;
    } else if (planar > 0.0f) {
        // 横・後ろへ向かう時と遠すぎる時は、画面の上でその向きのまま限度の所へ置く（流れはほぼ平行になる）。
        ndcX = x / planar * limit;
        ndcY = y / planar * limit;
    }
    outU = 0.5f + 0.5f * ndcX;
    outV = 0.5f - 0.5f * ndcY;
    return Clamp01((z + kBackwardFadeCos) / kBackwardFadeCos);
}

void CloudMountSpeedFx::StepCenter(CloudMount& mount, float u, float v, bool first, float dt) {
    if (first) {
        mount.speedFxCenterU = u;
        mount.speedFxCenterV = v;
        return;
    }
    mount.speedFxCenterU = Approach(mount.speedFxCenterU, u, mount.speedFxCenterSeconds, dt);
    mount.speedFxCenterV = Approach(mount.speedFxCenterV, v, mount.speedFxCenterSeconds, dt);
}

bool CloudMountSpeedFx::SphereOnScreen(const CloudMountSpeedFxView& view, Vec3 center, float radius, float& outU,
                                       float& outV, float& outRadius) {
    const Vec3 relative = VectorMath::Difference(center, view.eye);
    const float depth = Dot(relative, view.forward);
    if (depth < kMinimumDepth || view.tanHalfFov <= 0.0f || view.aspect <= 0.0f)
        return false;
    const float scale = 1.0f / (depth * view.tanHalfFov);
    outU = 0.5f + 0.5f * Dot(relative, view.right) * scale / view.aspect;
    outV = 0.5f - 0.5f * Dot(relative, view.up) * scale;
    // 画面の高さを 1 とした半径（NDC の縦 2 が画面の高さ 1）。
    outRadius = 0.5f * std::max(radius, 0.0f) * scale;
    return std::isfinite(outU) && std::isfinite(outV) && std::isfinite(outRadius);
}

bool CloudMountSpeedFx::ReadView(HIKARI::WorldView& world, HIKARI::GameProjectCameraViewSnapshot& snapshot,
                                 CloudMountSpeedFxView& view) {
    if (!world.GetCamera().TryGetViewSnapshot(snapshot))
        return false;
    const auto& pose = snapshot.pose;
    const Vec3 zero{};
    const Vec3 forward = VectorMath::Normalize(VectorMath::Difference(pose.target, pose.eye), zero);
    const Vec3 up = pose.up;
    // 画面の右＝前 × 上、画面の上＝右 × 前（前が +Z の時、右は −X）。SDK の ProjectWorldToScreen と同じ点に写ることを
    // 確かめのログ（probeHeading・probeGuard）で確かめた。
    const Vec3 right = VectorMath::Normalize(VectorMath::Cross(forward, up), zero);
    const Vec3 screenUp = VectorMath::Cross(right, forward);
    const float fov = snapshot.lens.verticalFovRadians;
    if ((forward.x == 0.0f && forward.y == 0.0f && forward.z == 0.0f) ||
        (right.x == 0.0f && right.y == 0.0f && right.z == 0.0f) || !(fov > 0.0f) || !(snapshot.aspectRatio > 0.0f))
        return false;
    view.eye = pose.eye;
    view.forward = forward;
    view.right = right;
    view.up = screenUp;
    view.tanHalfFov = std::tan(fov * 0.5f);
    view.aspect = snapshot.aspectRatio;
    return true;
}

bool CloudMountSpeedFx::Submit(HIKARI::WorldView& world, std::string_view profile, uint64_t sourceId, int priority,
                               float amount, float centerU, float centerV, const CloudMountSpeedFxGuard& guard) {
    HIKARI::GameProjectActionPostFrameRequest request{};
    request.sourceId = sourceId;
    request.priority = priority;
    request.values[kFrameSlot] = {amount, centerU, centerV, 0.0f};
    request.channelMasks[kFrameSlot] = kFrameMask;
    request.values[kGuardSlot] = {guard.u, guard.v, guard.radius, guard.enabled ? 1.0f : 0.0f};
    request.channelMasks[kGuardSlot] = kGuardMask;
    return world.GetPresentationVfx().SubmitActionPostProfile(profile, request);
}

} // namespace Project_TD2_2
