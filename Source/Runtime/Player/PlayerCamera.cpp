#include "PlayerCamera.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Extend/World.h"
#include "../Common/GameLog.h"
#include "../Common/VectorMath.h"
#include "Player.h"
#include "PlayerCameraInternal.h"
#include "PlayerRules.h"

namespace Project_TD2_2 {
namespace {

using namespace PlayerCameraDetail;
using VectorMath::kRadiansPerDegree;

// 競合の優先順位と識別子はゲームの規則であり、見た目の調整値ではない。エンジンの追従カメラ（優先度 0）より上。
constexpr uint64_t kPoseSource = 0x5444325002ull;
constexpr int kPosePriority = 300;
// 描画が止まった後の最初のフレームなどで、ならしが飛ばないようにする 1 回の上限（秒）。
constexpr float kMaximumStep = 0.05f;
// 注視点を視点から前へ置く距離 (m)。向きだけが意味を持つ。
constexpr float kLookDistance = 10.0f;
constexpr float kDefaultFovRadians = 1.04719755f;
// 軸から視点までの距離の下限 (m)。視点が軸に重ならないようにする。
constexpr float kMinimumCameraDistance = 0.1f;
// 見せ方（距離 m・角度 rad）が要求の値から Player の値へ戻り切ったとみなす差。戻り切ったらならしをやめる。
constexpr float kShapeSettleEpsilon = 1.0e-4f;
// 前後の遅れ：上限のこの割合までは遅れのまま、その先をなめらかに上限へ寄せる。
constexpr float kDepthLagKnee = 0.6f;
// 前後の遅れの上限が無い（0 以下）時に、回避の間の上限へ寄せる計算で使う大きな上限 (m)。
constexpr float kNoDepthLagLimit = 1000.0f;
// 視点の入力が途切れても、この秒は「動かしている間」とみなす（マウスは描画のフレームごとに必ず動きが来るとは限らない。
// 動かしている間のボスの近さの量を、途切れたフレームで動かさないように）。
constexpr float kLookActiveHoldSeconds = 0.25f;
// 演出のカメラの向きなどを単位ベクトルにする時の、長さの下限（これ以下は向きが決まらない）。
constexpr float kMinimumDirectionLength = 1.0e-5f;
// 置き直し：体が置いた所からこの距離 (m) の内に来たら着いたとみなし、カメラを据え直す。置いた所が少し宙でも、着いた
// 最初のフレームはまだ落ちきっていない。
constexpr float kSnapArriveMeters = 1.5f;
// 置き直し：体が着かないまま、この描画のフレーム数を待ったら、その場で据え直す（置き直しが断られた時に待ち続けない）。
constexpr int kSnapWaitFrames = 30;
// 置き直し：据え直した後、この秒は落ち着く前とみなす（やり直しの明けを待たせる）。エンジンの追従カメラ（場面の
// Gameplay Camera の CameraFollow）は置き直しを自分のならしで追い、エンジンが最後にかける壁当たりの確かめは、その
// 遅れた追従点から視点へ当たりを調べる。追従点が島の縁の陰を通る間（据え直しの約 0.3 秒後に数フレーム）、こちらの
// 姿勢が遅れた追従点の側へ引き戻されて画が跳ぶので、追従点が追いつくまで（155 m 先へ移っても約 0.4 秒）覆っておく。
constexpr float kSnapSettleSeconds = 0.5f;

// 要求の値（負は Player の値のまま）。
float RequestedOr(float requested, float fallback) { return requested >= 0.0f ? requested : fallback; }

// 見せ方の、Player の値（要求が無い時）。画角の 0 は「カメラの画角」（始める前は分からないので StepShape で決める）。
PlayerCameraShape DefaultShape(const Player& player) {
    return {player.cameraDistance, 0.0f, player.cameraEyeFloor, 0.0f, 0.0f};
}

// 要求はこのフレームだけ使い、消す（要求した側が消えても次のフレームへ残さない）。
CameraLimits TakeLimits(Player& player) {
    CameraLimits limits{player.cameraFollowSeconds, player.cameraVerticalSeconds, player.cameraVerticalDeadZone,
                        player.cameraMinPitch, player.cameraMaxPitch};
    limits.shape = DefaultShape(player);
    limits.shapeSeconds = limits.fovSeconds = limits.rollSeconds = player.cameraReleaseSeconds;
    if (player.cameraRequestPending) {
        const PlayerCameraRequest& request = player.cameraRequest;
        limits.followSeconds = RequestedOr(request.followSeconds, player.cameraFollowSeconds);
        limits.verticalSeconds = request.verticalSeconds;
        limits.verticalDeadZone = request.verticalDeadZone;
        limits.minPitch = request.minPitch;
        limits.maxPitch = request.maxPitch;
        limits.requested = true;
        limits.shape.distance = RequestedOr(request.distance, player.cameraDistance);
        limits.shape.fovRadians = request.fovDegrees > 0.0f ? request.fovDegrees * kRadiansPerDegree : 0.0f;
        limits.shape.eyeFloor = RequestedOr(request.eyeFloor, player.cameraEyeFloor);
        limits.shape.rollRadians = request.rollDegrees * kRadiansPerDegree;
        limits.shape.lookDownRadians = request.lookDownDegrees * kRadiansPerDegree;
        limits.fovKickRadians = request.fovKickDegrees * kRadiansPerDegree;
        limits.shapeSeconds = request.shapeSeconds;
        limits.fovSeconds = request.fovSeconds;
        limits.rollSeconds = request.rollSeconds;
        player.cameraReleaseSeconds = std::max(0.0f, request.releaseSeconds);
    }
    player.cameraRequestPending = false;
    // 見上げ・見下ろしの限度は別々に変えられるので、逆に入っていたら並べ替える（std::clamp は下限 > 上限で未定義）。
    if (limits.minPitch > limits.maxPitch)
        std::swap(limits.minPitch, limits.maxPitch);
    return limits;
}

void Start(HIKARI::WorldView& world, HIKARI::ObjectView camera, Player& player, Vec3 goal) {
    player.cameraReady = true;
    player.cameraYaw = std::atan2(player.facing.x, player.facing.z);
    player.cameraPitchNow = player.cameraPitch * kRadiansPerDegree;
    player.cameraYawVelocity = 0.0f;
    player.cameraPitchVelocity = 0.0f;
    player.cameraPivot = goal;
    player.cameraPivotVelocity = {};
    player.cameraLookIdleSeconds = 0.0f;
    player.freeRecenterRate = 0.0f;
    player.freeRecenterRateVelocity = 0.0f;
    player.freePitchReturnVelocity = 0.0f;
    player.cameraResetting = false;
    player.cameraCollisionOffsetCut = player.cameraCollisionOffsetVelocity = 0.0f;
    player.cameraCollisionCut = player.cameraCollisionVelocity = 0.0f;
    HIKARI::GameProjectCameraLens lens{};
    const bool hasLens = world.GetCamera().GetAuthoredLens(camera.GetHandle().value, lens);
    player.cameraFovRadians = hasLens && lens.verticalFovRadians > 0.0f ? lens.verticalFovRadians : kDefaultFovRadians;
}

// 前後の遅れの上限：knee までは遅れのまま、その先は上限へなめらかに寄せる（上限で急に止めると、回避の途中で
// カメラが急に速く動き出す）。limit が 0 以下なら上限なし。
float SoftLag(float lag, float limit) {
    if (limit <= 0.0f)
        return lag;
    const float knee = kDepthLagKnee * limit;
    const float size = std::abs(lag);
    if (size <= knee)
        return lag;
    return std::copysign(knee + (limit - knee) * std::tanh((size - knee) / (limit - knee)), lag);
}

// 軸（プレイヤーの少し上）を追う。水平は、カメラの水平の向きに沿った前後を cameraDepthFollowSeconds、
// 横を followSeconds でならす（前へ出る・下がると、画面の中で足の位置が動いてから戻る。距離がボスの大きさだけでなく足の
// 位置でも読める）。毎フレーム、いまの向きで前後と横に分け直す（速さも同じ向きで分ける）。騎乗などの外部の要求がある
// 間は前後も followSeconds。
// 上下は遊びの幅を超えた分だけゆっくり追う。吹っ飛びの放物線は追わない（跳ね上がって落ちるだけなので、
// 追うと画面が上下に揺れる）。
// 回避の間の前後の追い（rollCamera*）へ寄せる量を、回避に入ると rollCameraBlendSeconds、出ると
// rollCameraReleaseSeconds で 0〜1 の間を一定の速さで動かす（追いの速さ・遅れの上限が一度に変わらない）。
void StepRollWeight(Player& player, float dt) {
    const bool rolling = player.state == PlayerState::Roll;
    const float target = rolling ? 1.0f : 0.0f;
    const float seconds = rolling ? player.rollCameraBlendSeconds : player.rollCameraReleaseSeconds;
    if (seconds <= 0.0f) {
        player.cameraRollWeight = target;
        return;
    }
    const float step = dt / seconds;
    player.cameraRollWeight = target > player.cameraRollWeight ? std::min(target, player.cameraRollWeight + step)
                                                               : std::max(target, player.cameraRollWeight - step);
}

// 置き直し（StageSystem）を頼まれていて、体が置いた所へ着いた（か、待ちきった）フレームに true を返し、頼みを消す。
bool TakeSnap(Player& player, Vec3 body) {
    if (!player.cameraSnapRequested)
        return false;
    const Vec3 offset = VectorMath::Difference(body, player.cameraSnapAt);
    const bool arrived = VectorMath::Length(offset) <= kSnapArriveMeters;
    if (!arrived && ++player.cameraSnapWaitFrames < kSnapWaitFrames)
        return false;
    player.cameraSnapRequested = false;
    GameLog::InfoBounded<128>("PlayerCamera", "Snap arrived=%d wait=%d", arrived ? 1 : 0, player.cameraSnapWaitFrames);
    return true;
}

void FollowPivot(Player& player, const CameraLimits& limits, Vec3 goal, float dt) {
    Vec3& pivot = player.cameraPivot;
    Vec3& velocity = player.cameraPivotVelocity;
    const Vec3 forward{std::sin(player.cameraYaw), 0.0f, std::cos(player.cameraYaw)};
    const Vec3 right{-forward.z, 0.0f, forward.x};
    const auto along = [&](Vec3 v) { return v.x * forward.x + v.z * forward.z; };
    const auto across = [&](Vec3 v) { return v.x * right.x + v.z * right.z; };
    StepRollWeight(player, dt);
    float depthSeconds = limits.requested || player.cameraDepthFollowSeconds <= 0.0f ? limits.followSeconds
                                                                                     : player.cameraDepthFollowSeconds;
    // 上限なし（0 以下）は、寄せる計算のために十分大きな上限として扱う。
    float lagMax = player.cameraDepthLagMax > 0.0f ? player.cameraDepthLagMax : kNoDepthLagLimit;
    const float rollWeight = limits.requested ? 0.0f : player.cameraRollWeight;
    if (rollWeight > 0.0f) {
        if (player.rollCameraDepthFollowSeconds > 0.0f)
            depthSeconds += (player.rollCameraDepthFollowSeconds - depthSeconds) * rollWeight;
        if (player.rollCameraDepthLagMax > 0.0f)
            lagMax += (std::min(player.rollCameraDepthLagMax, lagMax) - lagMax) * rollWeight;
    }
    float alongVelocity = along(velocity);
    float acrossVelocity = across(velocity);
    const float goalAlong = along(goal);
    float pivotAlong = SmoothDamp(along(pivot), goalAlong, alongVelocity, depthSeconds, kNoSpeedLimit, dt);
    const float pivotAcross =
        SmoothDamp(across(pivot), across(goal), acrossVelocity, limits.followSeconds, kNoSpeedLimit, dt);
    if (!limits.requested)
        pivotAlong = goalAlong - SoftLag(goalAlong - pivotAlong, lagMax);
    pivot.x = forward.x * pivotAlong + right.x * pivotAcross;
    pivot.z = forward.z * pivotAlong + right.z * pivotAcross;
    velocity.x = forward.x * alongVelocity + right.x * acrossVelocity;
    velocity.z = forward.z * alongVelocity + right.z * acrossVelocity;
    player.cameraDepthLag = goalAlong - pivotAlong;
    float wantedHeight = pivot.y;
    if (player.state != PlayerState::Knockback) {
        const float rise = goal.y - pivot.y;
        const float excess = std::abs(rise) - std::max(0.0f, limits.verticalDeadZone);
        if (excess > 0.0f)
            wantedHeight = pivot.y + std::copysign(excess, rise);
    }
    pivot.y = SmoothDamp(pivot.y, wantedHeight, velocity.y, limits.verticalSeconds, kNoSpeedLimit, dt);
}

// 演出のカメラの姿勢と、ゲームのカメラの姿勢を混ぜる（位置は直線、見る向きは向きで、画角は直線。重み 1 でゲーム）。
void BlendCinematic(HIKARI::GameProjectCameraPose& pose, const PlayerCinematicRequest& cinematic) {
    using VectorMath::Difference;
    using VectorMath::Lerp;
    const float w = std::clamp(cinematic.gameWeight, 0.0f, 1.0f);
    if (w >= 1.0f)
        return;
    const auto unit = [](Vec3 v, Vec3 fallback) {
        const float length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
        return length > kMinimumDirectionLength ? Vec3{v.x / length, v.y / length, v.z / length} : fallback;
    };
    const Vec3 game = unit(Difference(pose.target, pose.eye), {0.0f, 0.0f, 1.0f});
    const Vec3 film = unit(Difference(cinematic.target, cinematic.eye), game);
    const Vec3 eye = Lerp(cinematic.eye, pose.eye, w);
    const Vec3 view = unit(Lerp(film, game, w), game);
    pose.eye = eye;
    pose.target = {eye.x + view.x * kLookDistance, eye.y + view.y * kLookDistance, eye.z + view.z * kLookDistance};
    pose.up = unit(Lerp({0.0f, 1.0f, 0.0f}, pose.up, w), {0.0f, 1.0f, 0.0f});
    pose.verticalFovRadians = cinematic.fovRadians + (pose.verticalFovRadians - cinematic.fovRadians) * w;
}

bool Settled(float now, float target) { return std::abs(now - target) <= kShapeSettleEpsilon; }

// 見せ方（距離・画角・視点の下限・傾き・見下ろし）を目標へならす。要求が一度も無い間と、戻り切った後は Player の値
// そのまま（ならさない。エディタで Player の値を変えるとすぐ効く）。
void StepShape(Player& player, const CameraLimits& limits, float dt) {
    PlayerCameraShape target = limits.shape;
    // 大きい相手と戦う間は、相手の側が決めた画角（要求が無い時だけ）。
    const bool giantFov = !limits.requested && player.giantLock.active && player.giantLock.fov > 0.0f;
    if (giantFov)
        target.fovRadians = player.giantLock.fov * kRadiansPerDegree;
    if (target.fovRadians <= 0.0f)
        target.fovRadians = player.cameraFovRadians;
    PlayerCameraShape& now = player.cameraShape;
    PlayerCameraShape& velocity = player.cameraShapeVelocity;
    if (!limits.requested && !giantFov && !player.cameraShaped) {
        now = target;
        velocity = {};
        return;
    }
    now.distance = SmoothDamp(now.distance, target.distance, velocity.distance, limits.shapeSeconds, kNoSpeedLimit, dt);
    now.eyeFloor = SmoothDamp(now.eyeFloor, target.eyeFloor, velocity.eyeFloor, limits.shapeSeconds, kNoSpeedLimit, dt);
    now.lookDownRadians = SmoothDamp(now.lookDownRadians, target.lookDownRadians, velocity.lookDownRadians,
                                     limits.shapeSeconds, kNoSpeedLimit, dt);
    now.fovRadians =
        SmoothDamp(now.fovRadians, target.fovRadians, velocity.fovRadians, limits.fovSeconds, kNoSpeedLimit, dt);
    now.rollRadians =
        SmoothDamp(now.rollRadians, target.rollRadians, velocity.rollRadians, limits.rollSeconds, kNoSpeedLimit, dt);
    const bool settled = Settled(now.distance, target.distance) && Settled(now.eyeFloor, target.eyeFloor) &&
                         Settled(now.lookDownRadians, target.lookDownRadians) &&
                         Settled(now.fovRadians, target.fovRadians) && Settled(now.rollRadians, target.rollRadians);
    player.cameraShaped = limits.requested || giantFov || !settled;
    if (!player.cameraShaped) {
        now = target;
        velocity = {};
    }
}

// このフレームの、ロックと自由視点で決まった向き・構図。BuildPose がそのまま使う。
struct Aim {
    Vec3 targetPoint{};
    bool locked = false;
    LockFraming framing{};
    float sideOffset = 0.0f;
};

// ロックの対象が無い時は、ロックの覚えを消す。
void NoteLockTarget(Player& player, bool locked, Vec3 targetPoint) {
    if (locked) {
        NoteLockJump(player, targetPoint);
        return;
    }
    player.lockPointKnown = false;
    player.lockReacquiring = false;
    player.lockTargetLast = {};
}

// 大きい相手が画面の外で技をためた時：自由視点の入力が無い間だけ、カメラをそちらへ少し振り向ける（向ける角は
// glanceDegrees まで。強さ glance は相手の側が上げ下げする）。
void Glance(Player& player, float dt) {
    const PlayerGiantLock& giant = player.giantLock;
    if (!giant.active || giant.glance <= 0.0f || giant.glanceSeconds <= 0.0f)
        return;
    const Vec3& pivot = player.cameraPivot;
    const float offsetX = giant.glancePoint.x - pivot.x;
    const float offsetZ = giant.glancePoint.z - pivot.z;
    if (std::hypot(offsetX, offsetZ) <= 1.0f)
        return;
    const float error = std::remainder(std::atan2(offsetX, offsetZ) - player.cameraYaw, VectorMath::kTau);
    const float limit = std::max(giant.glanceDegrees, 0.0f) * kRadiansPerDegree;
    const float step = std::clamp(error, -limit, limit) * std::clamp(giant.glance, 0.0f, 1.0f);
    player.cameraYaw += step * (1.0f - std::exp(-std::max(dt, 0.0f) / giant.glanceSeconds));
}

// ロック中は対象へ、演出中は演出の注視点へ向ける。自由視点の入力を受けた時だけ true を返す。
bool TurnCamera(HIKARI::WorldView& world, Player& player, const CameraLimits& limits, const Aim& aim, bool composing,
                float dt) {
    if (composing) {
        const float distance = std::max(kMinimumCameraDistance, limits.shape.distance + aim.framing.distanceAdd);
        const LockShot shot = MakeLockShot(world, player, aim.sideOffset, distance);
        TrackTarget(player, limits, aim.targetPoint, dt, &shot);
        return false;
    }
    if (aim.locked) {
        // 外部のカメラ要求がある間は、二人の構図の補正を掛けずに対象へ向ける。
        TrackTarget(player, limits, aim.targetPoint, dt, nullptr);
        return false;
    }
    if (player.cinematicPending) {
        // 演出の間は、ゲームのカメラを演出の向く点へ向けておく（戻った時にそちらを見ている）。
        TrackTarget(player, limits, player.cinematic.focus, dt, nullptr);
        return false;
    }
    const bool looked = FreeLook(world, player, limits, dt);
    if (!looked)
        Glance(player, dt);
    return looked;
}

// 向きの決定：軸を追い、ロックの見せ方と二人の構図、自由視点の自動の動き、見せ方のならしまでを進める。
Aim StepAim(HIKARI::WorldView& world, Player& player, const CameraLimits& limits, bool resetRequested, Vec3 body,
            Vec3 goal, float dt) {
    FollowPivot(player, limits, goal, dt);
    Aim aim;
    aim.locked = LockPoint(world, player, aim.targetPoint);
    NoteLockTarget(player, aim.locked, aim.targetPoint);
    // 距離に合わせた見せ方と二人の構図（騎乗などの外部の要求がある間は使わない＝要求の見せ方のまま）。
    const bool composing = aim.locked && !limits.requested;
    const float flatDistance = std::hypot(aim.targetPoint.x - body.x, aim.targetPoint.z - body.z);
    aim.framing = StepLockFraming(player, composing, flatDistance, dt);
    StepLockRush(player, composing, body, aim.targetPoint, dt, aim.framing);
    Vec3 lineForward{};
    const bool hasLine = aim.locked && LineForward(body, aim.targetPoint, lineForward);
    StepLockSide(player, composing, hasLine, lineForward, dt);
    // 肩越しのずらしは、ロックの重みに合わせて、プレイヤーが立つ側へ寄せる（側が反対なら、ずらしも反対）。
    aim.sideOffset = VectorMath::Lerp(player.cameraSideOffset, -std::abs(player.cameraSideOffset) * player.lockSide,
                                      player.lockAmount);
    const bool looked = TurnCamera(world, player, limits, aim, composing, dt);
    // 自由視点の自動の動き。ロック中・演出・騎乗の間はしない（視点の入力を待つ秒も、その間は数え直す。
    // ロックを切った直後・演出の後に、すぐ回り出さないように）。
    const bool freeAuto = !aim.locked && !player.cinematicPending && !limits.requested;
    player.cameraLookIdleSeconds = freeAuto && !looked ? player.cameraLookIdleSeconds + dt : 0.0f;
    if (freeAuto) {
        StepFreeAuto(player, limits, looked, resetRequested, dt);
    } else {
        player.cameraResetting = false;
        StopFreeAuto(player);
    }
    const bool holdBossAware =
        aim.locked || player.cinematicPending || (freeAuto && player.cameraLookIdleSeconds < kLookActiveHoldSeconds);
    StepBossAware(player, limits.requested, holdBossAware, body, dt);
    StepMoveForward(player, composing, hasLine, lineForward);
    StepShape(player, limits, dt);
    return aim;
}

// 作った姿勢と、確かめの記録に使う、視点とその距離（壁で縮めた後）。
struct BuiltPose {
    HIKARI::GameProjectCameraPose pose{};
    Vec3 eye{};
    float distance = 0.0f;
};

// 見ている向きに直交する上を、右へ rollRadians 傾ける（右へ旋回すると右へ傾く）。
Vec3 RolledUp(Vec3 flatForward, Vec3 right, float viewPitch, float rollRadians) {
    const float rollCos = std::cos(rollRadians);
    const float rollSin = std::sin(rollRadians);
    const Vec3 viewUp{flatForward.x * std::sin(viewPitch), std::cos(viewPitch), flatForward.z * std::sin(viewPitch)};
    return {viewUp.x * rollCos + right.x * rollSin, viewUp.y * rollCos, viewUp.z * rollCos + right.z * rollSin};
}

// 向きと見せ方から、視点と注視点を作る。
BuiltPose BuildPose(HIKARI::WorldView& world, uint64_t self, Player& player, const CameraLimits& limits, const Aim& aim,
                    float dt) {
    const PlayerCameraShape& shape = player.cameraShape;
    const LockFraming& framing = aim.framing;
    // ボスが近い時の引きと見下ろし。ロックの重みの分だけ抜く（ロック中はロックの見せ方だけ）。見下ろしは、
    // 足して限度の外へ出す分は足さない（もう外にある時は、そこから動かさない）。
    const float aware = player.freeBossAware * (1.0f - player.lockAmount);
    const float orbitPitch = std::clamp(player.cameraPitchNow + aware * player.freeBossAwarePitch * kRadiansPerDegree,
                                        std::min(player.cameraPitchNow, limits.minPitch * kRadiansPerDegree),
                                        std::max(player.cameraPitchNow, limits.maxPitch * kRadiansPerDegree));
    const float pitchCos = std::cos(orbitPitch);
    const float pitchSin = std::sin(orbitPitch);
    const Vec3 flatForward{std::sin(player.cameraYaw), 0.0f, std::cos(player.cameraYaw)};
    const Vec3 forward{flatForward.x * pitchCos, -pitchSin, flatForward.z * pitchCos};
    const Vec3 right{-flatForward.z, 0.0f, flatForward.x};
    player.cameraLook = forward;
    // 見上げる向きでは視点が軸より下がる。地面へ潜らない所まで寄せる。
    float distance =
        std::max(kMinimumCameraDistance, shape.distance + framing.distanceAdd + aware * player.freeBossAwarePullBack);
    if (pitchSin < 0.0f)
        distance = std::min(distance, std::max(0.0f, shape.eyeFloor) / -pitchSin);
    // 視点と注視点を同じだけ横へずらす（プレイヤーが画面の中心から少し外れ、見ている向きは変わらない）。
    // ロック中は軸を少し上げる（framing.rise。近い時に大きいボスを見上げやすく）。
    Vec3 axis{player.cameraPivot.x + right.x * aim.sideOffset, player.cameraPivot.y + framing.rise,
              player.cameraPivot.z + right.z * aim.sideOffset};
    // 壁・岩・地形へ潜らない：ずらしと距離を、当たった所の手前まで縮める（何も無い所ではそのまま）。
    // 二人の構図（MakeLockShot）は縮める前のずらし・距離で決める（壁で縮めた分が向きの判断へ戻って、
    // 回り出さないように）。
    distance =
        AvoidWalls(world, self, player, player.cameraPivot, {-forward.x, -forward.y, -forward.z}, distance, dt, axis);
    BuiltPose built;
    built.distance = distance;
    built.eye = {axis.x - forward.x * distance, axis.y - forward.y * distance, axis.z - forward.z * distance};
    // 見せるだけの見下ろし：視点はそのまま、見る向きだけ下げる（プレイヤーが画面の少し上へ寄り、進む先が見える）。
    // ロック中の見上げ（framing.lookUp）も同じ仕組みで、見る向きだけ上げる（プレイヤーが画面の下の方に残る）。
    const float viewPitch = orbitPitch + shape.lookDownRadians - framing.lookUp;
    Vec3 view = forward;
    Vec3 from = axis;
    float reach = kLookDistance;
    if (shape.lookDownRadians != 0.0f || framing.lookUp != 0.0f) {
        view = {flatForward.x * std::cos(viewPitch), -std::sin(viewPitch), flatForward.z * std::cos(viewPitch)};
        from = built.eye;
        reach = distance + kLookDistance;
    }
    built.pose.eye = built.eye;
    built.pose.target = {from.x + view.x * reach, from.y + view.y * reach, from.z + view.z * reach};
    built.pose.up = {0.0f, 1.0f, 0.0f};
    if (shape.rollRadians != 0.0f)
        built.pose.up = RolledUp(flatForward, right, viewPitch, shape.rollRadians);
    built.pose.verticalFovRadians = shape.fovRadians + limits.fovKickRadians;
    return built;
}

// 姿勢を出し、ロックの印と確かめの記録を出す。
void SubmitPose(HIKARI::WorldView& world, HIKARI::ObjectView camera, Player& player, const CameraLimits& limits,
                const Aim& aim, const BuiltPose& built, Vec3 body, float dt) {
    HIKARI::GameProjectCameraPoseRequest request{};
    request.cameraObjectHandle = camera.GetHandle().value;
    request.sourceId = kPoseSource;
    request.priority = kPosePriority;
    request.pose = built.pose;
    // 演出のカメラ（ボスの登場）：ゲームのカメラの姿勢と重みで混ぜる。最後は重み 1 で、切れ目なくゲームのカメラへ戻る。
    // 演出の間（混ぜている間・入力を止めている間）は、ロックの印を出さない。
    const bool cinematic = player.cinematicPending || player.cinematicHold > 0;
    if (player.cinematicPending) {
        BlendCinematic(request.pose, player.cinematic);
        player.cinematicPending = false;
    }
    player.cameraAccepted = world.GetCamera().SubmitPose(request);
    DrawLockMarker(world, player, request.pose, aim.locked && !cinematic, aim.targetPoint, dt);
    if (player.cameraTrace)
        Trace(world, player, body, aim.locked, built.eye, built.distance, request.pose.verticalFovRadians,
              limits.followSeconds, dt);
}

} // namespace

void PlayerCamera::Update(HIKARI::WorldView& world, HIKARI::ObjectView object, Player& player, float dt, float alpha) {
    const CameraLimits limits = TakeLimits(player);
    // ロックする相手が無い時のロックの押し。自由視点でない間に来たものも、ここで消す（後へ残さない）。
    const bool resetRequested = std::exchange(player.cameraResetRequested, false);
    const auto camera = HIKARI::Extend::ObjectOf(player.camera);
    HIKARI::GameProjectTransform body{};
    if (!camera.IsValid() || !object.GetWorldTransform(body)) {
        player.cameraAccepted = false;
        return;
    }
    dt = std::clamp(dt, 0.0f, kMaximumStep);
    // 体は描かれる位置（tick の間の補間）で追う。tick ごとの段の位置で追うと、描画が tick より速い時に
    // カメラががくつく。
    body.position = PlayerRules::PresentedPosition(player, body.position, alpha);
    const Vec3 goal{body.position.x, body.position.y + player.cameraPivotHeight, body.position.z};
    // 置き直した体が着いたら、追いかけずに体の後ろへ据え直す（向きは体の向き、軸は体の上、ならしの速さは 0）。
    const bool snapped = TakeSnap(player, body.position);
    if (!player.cameraReady || snapped)
        Start(world, camera, player, goal);
    player.cameraSnapSettleSeconds =
        snapped ? kSnapSettleSeconds : std::max(0.0f, player.cameraSnapSettleSeconds - dt);
    const Aim aim = StepAim(world, player, limits, resetRequested, body.position, goal, dt);
    const BuiltPose built = BuildPose(world, object.GetHandle().value, player, limits, aim, dt);
    SubmitPose(world, camera, player, limits, aim, built, body.position, dt);
}

} // namespace Project_TD2_2
