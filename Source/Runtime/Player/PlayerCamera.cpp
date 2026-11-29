#include "PlayerCamera.h"

#include <algorithm>
#include <chrono>
#include <utility>
#include <cmath>
#include <cstdio>
#include <limits>

#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Project/ProjectLog.h"
#include "HIKARI/Project/UiView.h"
#include "Player.h"
#include "PlayerRules.h"
#include "../Common/VectorMath.h"
#include "HIKARI/Extend/World.h"

namespace Project_TD2_2 {
namespace {

// 競合の優先順位と識別子はゲームの規則であり、見た目の調整値ではない。エンジンの追従カメラ（優先度 0）より上。
constexpr uint64_t kPoseSource = 0x5444325002ull;
constexpr int kPosePriority = 300;
using VectorMath::kTau;
using VectorMath::kRadiansPerDegree;
// 描画が止まった後の最初のフレームなどで、ならしが飛ばないようにする 1 回の上限（秒）。
constexpr float kMaximumStep = 0.05f;
// 対象がほぼ真上・真下にいる間は水平の向きが決まらないので、これより近い間は向きを変えない (m)。
constexpr float kMinimumAimDistance = 0.3f;
// 注視点を視点から前へ置く距離 (m)。向きだけが意味を持つ。
constexpr float kLookDistance = 10.0f;
constexpr float kDefaultFovRadians = 1.04719755f;
constexpr float kNoSpeedLimit = std::numeric_limits<float>::infinity();
// 見せ方（距離 m・角度 rad）が要求の値から Player の値へ戻り切ったとみなす差。戻り切ったらならしをやめる。
constexpr float kShapeSettleEpsilon = 1.0e-4f;
// 二人の構図（c-0b0373）で使う規則の値。
// 画面の縦横比が分からない時（描けた画面の写しが無い時）の値。
constexpr float kReferenceAspect = 16.0f / 9.0f;
// 横への入力として数える倒し量（斜めの前進でも側が移らないように、半分より倒した時だけ）。
constexpr float kSideInputThreshold = 0.5f;
// ロックの重みがこれより小さくなったら、側を肩越しのずらしの側へ戻す（次にロックした時はそこから始める）。
constexpr float kLockSideResetAmount = 0.01f;
// 対象がカメラのこれより手前（m）にある時は、画面の外として扱う。
constexpr float kMinimumShotDepth = 0.1f;
// 移動の前を対象へ向けるのは、カメラの向きと対象の向きの差がこの角（度）より小さい間。差が大きい（ロックした直後に
// 対象が後ろにいて、カメラがまだ回っている）間はカメラの向きのままにし、その間はなめらかに混ぜる。
constexpr float kMoveBasisTurnStartDegrees = 80.0f;
constexpr float kMoveBasisTurnEndDegrees = 140.0f;
// 構図のずらしの角・遊びが、この角（rad）より小さく残っていたら、向き直しの間を終える。
constexpr float kReacquireDoneRadians = 3.0f * kRadiansPerDegree;
// 前後の遅れ（c-be1040）：上限のこの割合までは遅れのまま、その先をなめらかに上限へ寄せる。
constexpr float kDepthLagKnee = 0.6f;
// 突っ込み（c-be1040）：ボスの近づく速さをならす長さ（秒。tick ごとに段になる位置の差を、描画のフレームで均す）。
constexpr float kRushSpeedSmoothSeconds = 0.1f;
// 自由視点の自動の動き（c-895d0b）で使う規則の値。
// 視点の入力として数えるスティックの倒し量（遊びの中の小さなずれで、自動の動きが止まり続けないように）。
constexpr float kLookStickThreshold = 0.1f;
// 視点の入力が途切れても、この秒は「動かしている間」とみなす（マウスは描画のフレームごとに必ず動きが来るとは限らない。
// 動かしている間のボスの近さの量を、途切れたフレームで動かさないように）。
constexpr float kLookActiveHoldSeconds = 0.25f;
// 移動の入力として数える倒し量（背中側へ戻す）。
constexpr float kRecenterInputThreshold = 0.1f;
// 背中側へ戻す速さを、目標の速さへ寄せるならし（秒。臨界減衰のばねで、速さの変わり方も跳ばない）。急に回り出す・急に
// 止まると酔うので、出だしと止まり際をならす。視点の入力が来た時だけは、ならさずにすぐ止める（マウスに逆らって回らない）。
constexpr float kRecenterRateSeconds = 0.25f;
// 後ろへ走る判定の境で戻す速さが跳ばないように、境の手前のこの角（度）の間で、なめらかに 0 へ落とす。
constexpr float kRecenterBackFadeDegrees = 20.0f;
// 壁・岩・地形へ潜らない（c-f7a9d2）で使う規則の値。
// カメラがよけない物（プレイヤー・ボス）に当たった時、その向こうから投げ直す回数の上限（球を投げる回数の合計）。これでも
// よけない物に当たり続ける（ボスの中に軸がある等）時は、当たりなしとみなす（縮めない）。
constexpr int kCollisionCastTries = 3;
// 寄せるならしの間も、視点が当たった所（球が面に触れる所）より、球の半径のこの割合より奥へは行かせない。回した先に急に
// 柱が現れた時などに、ならしの数フレームの間、視点が面の向こうへ出て中が見えないように。
constexpr float kCollisionDeepShare = 0.5f;
// 縮める長さがこれ (m) より短くなり、当たりも無ければ 0 にする（何も無い所で、前と同じ姿勢の式・値に戻すため）。
constexpr float kCollisionSettleMeters = 1.0e-4f;
// これより短い長さ (m) へは球を投げない（向きが決まらない）。
constexpr float kCollisionMinimumReach = 1.0e-3f;
// 当たった所（球が面に触れる所）から、さらにこの長さ (m) 手前で止める。エンジンは出した姿勢の後にも、Gameplay Camera の
// CameraFollow の当たり（球 0.25 m・余白 0.08 m）で視点を押し戻すので、それより少し離して止め、二つが重なって視点が
// 二段に動かないようにする。
constexpr float kCollisionPadding = 0.1f;

using Vec3 = HIKARI::GameProjectFloat3;

// このフレームのカメラの追い方と見上げの限度（度）、見せ方の目標。外部の要求（騎乗中など）があればそれ、
// 無ければ Player の値（見せ方は Player の値へ戻す）。
struct CameraLimits {
    float followSeconds = 0.0f;
    float verticalSeconds = 0.0f;
    float verticalDeadZone = 0.0f;
    float minPitch = 0.0f;
    float maxPitch = 0.0f;
    bool requested = false;
    PlayerCameraShape shape{};
    float fovKickRadians = 0.0f;
    float shapeSeconds = 0.0f;
    float fovSeconds = 0.0f;
    float rollSeconds = 0.0f;
};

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

// 臨界減衰のばね。目標が急に動いても、出だしも止まり際もなめらかに追う。maximumSpeed は追う速さの上限。
float SmoothDamp(float current, float target, float& velocity, float smoothSeconds, float maximumSpeed, float dt) {
    if (dt <= 0.0f)
        return current;
    if (smoothSeconds <= 0.0001f) {
        velocity = 0.0f;
        return target;
    }
    const float omega = 2.0f / smoothSeconds;
    const float x = omega * dt;
    const float decay = 1.0f / (1.0f + x + 0.48f * x * x + 0.235f * x * x * x);
    const float limit = maximumSpeed * smoothSeconds;
    const float change = std::clamp(current - target, -limit, limit);
    const float reachable = current - change;
    const float step = (velocity + omega * change) * dt;
    velocity = (velocity - omega * step) * decay;
    float result = reachable + (change + step) * decay;
    // 目標を行き過ぎたら、そこで止める。
    if ((target - current > 0.0f) == (result > target)) {
        result = target;
        velocity = 0.0f;
    }
    return result;
}

// 角度（rad）の版。近いほうの回りで追う。
float SmoothDampAngle(float current, float target, float& velocity, float smoothSeconds, float maximumSpeed, float dt) {
    return SmoothDamp(current, current + std::remainder(target - current, kTau), velocity, smoothSeconds, maximumSpeed,
                      dt);
}

// ロックオン中に見る点（PlayerRules::LockAimPoint。照準と同じ点）。ロックしていない・対象が無い時は false。
bool LockPoint(HIKARI::WorldView& world, const Player& player, Vec3& outPoint) {
    if (!player.lockedOn)
        return false;
    const auto target = world.FindObject(player.lockTargetHandle);
    HIKARI::GameProjectTransform transform{};
    if (!target.IsValid() || !target.GetWorldTransform(transform))
        return false;
    outPoint = PlayerRules::LockAimPoint(player, transform.position);
    return true;
}

using VectorMath::Lerp;

// a 以下で 0、b 以上で 1、その間はなめらかに（a ≥ b なら a で切り替える）。
float SmoothStep(float a, float b, float x) {
    if (b <= a)
        return x < a ? 0.0f : 1.0f;
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// 二人の構図（c-0b0373）。ロック中に TrackTarget が向きを決めるのに使う、このフレームの値。
struct LockShot {
    float angle = 0.0f;        // 二人を結ぶ線から外す角 (rad)
    float side = 1.0f;         // 画面でプレイヤーが立つ側（+1 右、−1 左。移る間は間の値）
    float sideOffset = 0.0f;   // 軸の横ずらし (m。負で左)
    float distance = 0.0f;     // 軸から視点までの水平の距離 (m)
    float tanHalfWidth = 1.0f; // 画面の横の半分の画角の tan
};

// 向き yaw の時、対象の見る点が画面の横のどこに来るか（画面の幅に対する割合。中央 0、右が正）。水平の面だけで見る
// （見下ろし・見上げで変わる分は小さく、遊びの判断には効かない）。対象がカメラのすぐ前より手前なら、その側の端の外。
float ScreenShare(Vec3 pivot, float yaw, const LockShot& shot, Vec3 point) {
    const Vec3 forward{std::sin(yaw), 0.0f, std::cos(yaw)};
    const Vec3 right{-forward.z, 0.0f, forward.x};
    const float eyeX = pivot.x + right.x * shot.sideOffset - forward.x * shot.distance;
    const float eyeZ = pivot.z + right.z * shot.sideOffset - forward.z * shot.distance;
    const float depth = (point.x - eyeX) * forward.x + (point.z - eyeZ) * forward.z;
    const float across = (point.x - eyeX) * right.x + (point.z - eyeZ) * right.z;
    if (depth < kMinimumShotDepth)
        return std::copysign(1.0f, across);
    return across / depth / (2.0f * shot.tanHalfWidth);
}

// 画面の遊び：構図の位置からのずれ size（画面の幅の割合）のうち、追う分。dead 以下は 0（回らない）、soft 以上は
// 全部（遊びなしで追う）、その間は境で跳ばないようになめらかに増やす。soft が dead 以下なら、はみ出た分だけ追う。
float FollowShare(float size, float dead, float soft) {
    if (size <= dead)
        return 0.0f;
    if (soft <= dead)
        return size - dead;
    return size - dead * (1.0f - SmoothStep(dead, soft, size));
}

// 構図の向き（線から side × angle だけ外した向き）へ回る目標。対象の見る点が構図の位置から遊びの中にある間は、いまの
// 向きのまま。プレイヤーが右（side > 0）ならボスは左にいて、左へずれる（ずれ < 0）のがプレイヤーから離れる側。
// 遊びで残すずれの角は lockScreenDeadZoneMaxAngle まで（近い時に画面の少しのずれが大きな回り込みにならないように）。
float ComposedYaw(const Player& player, Vec3 pivot, float lineYaw, const LockShot& shot, Vec3 point) {
    const float wantedYaw = lineYaw - shot.side * shot.angle;
    const float error = std::remainder(wantedYaw - player.cameraYaw, kTau);
    const float drift = ScreenShare(pivot, player.cameraYaw, shot, point) - ScreenShare(pivot, wantedYaw, shot, point);
    const bool outward = drift * shot.side < 0.0f;
    const float dead = outward ? player.lockScreenDeadZone : player.lockScreenDeadZoneInner;
    const float size = std::abs(drift);
    float share = size > 1.0e-6f ? FollowShare(size, dead, player.lockScreenSoftZone) / size : 1.0f;
    const float maxLeft = player.lockScreenDeadZoneMaxAngle * kRadiansPerDegree;
    if (std::abs(error) > maxLeft)
        share = std::max(share, 1.0f - maxLeft / std::abs(error));
    return player.cameraYaw + error * share;
}

// ロックの見せ方（c-880340）。近さ（1 で近い）とロックの重みで、Player の値から混ぜた、このフレームの値。
struct LockFraming {
    float distanceAdd = 0.0f; // 見せ方の距離に足す (m)
    float rise = 0.0f;        // 軸を上げる (m)
    float lookUp = 0.0f;      // 見る向きだけの見上げ (rad)
};

// 対象との水平の距離から、近さとロックの重みをならす。ロックしていない・外部の要求（騎乗）の間は重みを 0 へ戻す。
LockFraming StepLockFraming(Player& player, bool locked, float flatDistance, float dt) {
    const bool active = locked;
    if (active) {
        const float nearness = 1.0f - SmoothStep(player.lockNearDistance, player.lockFarDistance, flatDistance);
        player.lockNearness = SmoothDamp(player.lockNearness, nearness, player.lockNearnessVelocity,
                                         player.lockFramingSeconds, kNoSpeedLimit, dt);
    }
    player.lockAmount = SmoothDamp(player.lockAmount, active ? 1.0f : 0.0f, player.lockAmountVelocity,
                                   player.lockFramingSeconds, kNoSpeedLimit, dt);
    const float n = player.lockNearness;
    const float w = player.lockAmount;
    LockFraming framing;
    framing.distanceAdd =
        w * (Lerp(player.lockCameraDistanceFar, player.lockCameraDistanceNear, n) - player.cameraDistance);
    framing.rise = w * Lerp(player.lockPivotRiseFar, player.lockPivotRiseNear, n);
    framing.lookUp = w * Lerp(player.lockLookUpFar, player.lockLookUpNear, n) * kRadiansPerDegree;
    return framing;
}

// 対象が跳んだ（隠れた・一瞬で離れた所へ現れた・切り替わった）かを見て、向き直しの間かを決める。
void NoteLockJump(Player& player, Vec3 targetPoint) {
    const bool switched = player.lockTargetLast.value != player.lockTargetHandle.value;
    const bool jumped = player.lockPointKnown &&
                        std::hypot(targetPoint.x - player.lockPointLast.x, targetPoint.z - player.lockPointLast.z) >
                            player.lockJumpDistance;
    if (player.lockReacquireEnabled && player.lockPointKnown && (switched || jumped))
        player.lockReacquiring = true;
    if (!player.lockReacquireEnabled)
        player.lockReacquiring = false;
    player.lockPointLast = targetPoint;
    player.lockPointKnown = true;
    player.lockTargetLast = player.lockTargetHandle;
}

// プレイヤーから対象への水平の向き（単位ベクトル）。近すぎて決まらない時は false。
bool LineForward(Vec3 body, Vec3 targetPoint, Vec3& outForward) {
    const float x = targetPoint.x - body.x;
    const float z = targetPoint.z - body.z;
    const float length = std::hypot(x, z);
    if (length <= kMinimumAimDistance)
        return false;
    outForward = {x / length, 0.0f, z / length};
    return true;
}

// 画面でプレイヤーが立つ側（c-0b0373）。ロックを始める時は肩越しのずらしと同じ側。横への入力が lockSideSwitchSeconds
// 続いたら、その向きの側へ lockSideMoveSeconds でならして移る（横へ動いた向きに付いていく。小刻みな左右では移らない）。
// active はロックの構図を使っている間（ロック中で、騎乗などの外部の要求が無い）。
void StepLockSide(Player& player, bool active, bool hasLine, Vec3 lineForward, float dt) {
    const float home = player.cameraSideOffset > 0.0f ? -1.0f : 1.0f;
    if (!active) {
        player.lockSideTimer = 0.0f;
        if (player.lockAmount < kLockSideResetAmount) {
            player.lockSide = player.lockSideTarget = home;
            player.lockSideVelocity = 0.0f;
        }
        return;
    }
    // 線の右（画面の右）への入力の量。移動の前は対象への向きなので、スティックの左右とほぼ同じ。
    const float across = hasLine ? player.moveInput.z * lineForward.x - player.moveInput.x * lineForward.z : 0.0f;
    const bool pushing = std::abs(across) >= kSideInputThreshold && across * player.lockSideTarget < 0.0f;
    player.lockSideTimer = pushing ? player.lockSideTimer + dt : 0.0f;
    if (player.lockSideSwitchSeconds > 0.0f && player.lockSideTimer >= player.lockSideSwitchSeconds) {
        player.lockSideTarget = -player.lockSideTarget;
        player.lockSideTimer = 0.0f;
    }
    player.lockSide = SmoothDamp(player.lockSide, player.lockSideTarget, player.lockSideVelocity,
                                 player.lockSideMoveSeconds, kNoSpeedLimit, dt);
}

// 移動の入力の前（c-0b0373）。ロック中はプレイヤーから対象への向き（カメラを線から外しても、前で対象へまっすぐ進み、
// 横で相手の周りを回る）。ロックした直後で対象が後ろにいてカメラがまだ回っている間はカメラの向きのまま、回り終わるに
// つれて対象の向きへ寄せる。ロックを切った後は、ロックの重みが抜けるのに合わせてカメラの向きへ戻す。
void StepMoveForward(Player& player, bool active, bool hasLine, Vec3 lineForward) {
    if (active && hasLine) {
        player.lockMoveYaw = std::atan2(lineForward.x, lineForward.z);
        player.lockMoveYawKnown = true;
    }
    if (!active && player.lockAmount < kLockSideResetAmount)
        player.lockMoveYawKnown = false;
    float yaw = player.cameraYaw;
    if (player.lockMoveYawKnown) {
        const float gap = std::remainder(player.lockMoveYaw - player.cameraYaw, kTau);
        float weight = 1.0f - SmoothStep(kMoveBasisTurnStartDegrees * kRadiansPerDegree,
                                         kMoveBasisTurnEndDegrees * kRadiansPerDegree, std::abs(gap));
        if (!active)
            weight *= player.lockAmount;
        yaw += gap * weight;
    }
    player.moveForward = {std::sin(yaw), 0.0f, std::cos(yaw)};
}

// ボスの突っ込み（c-be1040）：対象の見る点の動きから、プレイヤーへ近づく水平の速さを出し（ボスの AI は読まない）、
// lockRushSpeedMin を超えた分に応じて、カメラを下げて上げる。近づきが止まったら lockRushReleaseSeconds で戻す。対象が跳んだ
// （隠れて現れた・切り替えた）フレームは速さに入れない。active はロックの構図を使っている間。framing に足す。
void StepLockRush(Player& player, bool active, Vec3 body, Vec3 targetPoint, float dt, LockFraming& framing) {
    float wanted = 0.0f;
    if (active && dt > 0.0f) {
        const float toPlayerX = body.x - targetPoint.x;
        const float toPlayerZ = body.z - targetPoint.z;
        const float length = std::hypot(toPlayerX, toPlayerZ);
        if (player.lockRushPointKnown && length > kMinimumAimDistance) {
            const float moveX = targetPoint.x - player.lockRushPoint.x;
            const float moveZ = targetPoint.z - player.lockRushPoint.z;
            if (std::hypot(moveX, moveZ) <= player.lockJumpDistance) {
                const float approach = (moveX * toPlayerX + moveZ * toPlayerZ) / (length * dt);
                const float k = 1.0f - std::exp(-dt / kRushSpeedSmoothSeconds);
                player.lockRushSpeed += (approach - player.lockRushSpeed) * k;
            }
        }
        player.lockRushPoint = targetPoint;
        player.lockRushPointKnown = true;
        const float span = std::max(0.01f, player.lockRushSpeedFull - player.lockRushSpeedMin);
        wanted = std::clamp((player.lockRushSpeed - player.lockRushSpeedMin) / span, 0.0f, 1.0f);
    } else {
        player.lockRushPointKnown = false;
        player.lockRushSpeed = 0.0f;
    }
    const float seconds = wanted > player.lockRushAmount ? player.lockRushAttackSeconds : player.lockRushReleaseSeconds;
    player.lockRushAmount =
        SmoothDamp(player.lockRushAmount, wanted, player.lockRushAmountVelocity, seconds, kNoSpeedLimit, dt);
    framing.distanceAdd += player.lockRushAmount * player.lockRushPullBack;
    framing.rise += player.lockRushAmount * player.lockRushRise;
}

// このフレームの二人の構図。distance は軸から視点までの距離（見下ろしの前）。
LockShot MakeLockShot(HIKARI::WorldView& world, const Player& player, float sideOffset, float distance) {
    LockShot shot;
    shot.angle = Lerp(player.lockShotAngleFar, player.lockShotAngleNear, player.lockNearness) * kRadiansPerDegree;
    shot.side = player.lockSide;
    shot.sideOffset = sideOffset;
    shot.distance = distance * std::cos(player.cameraPitchNow);
    float aspect = kReferenceAspect;
    HIKARI::GameProjectCameraViewSnapshot snapshot{};
    if (world.GetCamera().TryGetViewSnapshot(snapshot) && snapshot.aspectRatio > 0.0f)
        aspect = snapshot.aspectRatio;
    const float fov = player.cameraShape.fovRadians > 0.0f ? player.cameraShape.fovRadians : player.cameraFovRadians;
    shot.tanHalfWidth = std::max(1.0e-3f, std::tan(fov * 0.5f) * aspect);
    return shot;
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

// 前後の遅れの上限（c-be1040）：knee までは遅れのまま、その先は上限へなめらかに寄せる（上限で急に止めると、回避の途中で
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

// 軸（プレイヤーの少し上）を追う。水平は、カメラの水平の向きに沿った前後を cameraDepthFollowSeconds、横を followSeconds で
// ならす（c-be1040：前へ出る・下がると、画面の中で足の位置が動いてから戻る。距離がボスの大きさだけでなく足の位置でも読める）。
// 毎フレーム、いまの向きで前後と横に分け直す（速さも同じ向きで分ける）。騎乗などの外部の要求がある間は前後も followSeconds。
// 上下は遊びの幅を超えた分だけゆっくり追う。吹っ飛びの放物線は追わない（跳ね上がって落ちるだけなので、追うと画面が上下に
// 揺れる）。
void FollowPivot(Player& player, const CameraLimits& limits, Vec3 goal, float dt) {
    Vec3& pivot = player.cameraPivot;
    Vec3& velocity = player.cameraPivotVelocity;
    const Vec3 forward{std::sin(player.cameraYaw), 0.0f, std::cos(player.cameraYaw)};
    const Vec3 right{-forward.z, 0.0f, forward.x};
    const auto along = [&](Vec3 v) { return v.x * forward.x + v.z * forward.z; };
    const auto across = [&](Vec3 v) { return v.x * right.x + v.z * right.z; };
    const float depthSeconds = limits.requested || player.cameraDepthFollowSeconds <= 0.0f
                                   ? limits.followSeconds
                                   : player.cameraDepthFollowSeconds;
    float alongVelocity = along(velocity);
    float acrossVelocity = across(velocity);
    const float goalAlong = along(goal);
    float pivotAlong = SmoothDamp(along(pivot), goalAlong, alongVelocity, depthSeconds, kNoSpeedLimit, dt);
    const float pivotAcross =
        SmoothDamp(across(pivot), across(goal), acrossVelocity, limits.followSeconds, kNoSpeedLimit, dt);
    if (!limits.requested)
        pivotAlong = goalAlong - SoftLag(goalAlong - pivotAlong, player.cameraDepthLagMax);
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

// ロックオン中：対象の向きへ回る。回る速さに上限を付け、対象が背後へ現れても振り回さない。
// 対象が高い所にいる時（ボスの跳躍）は、その分だけ見上げる。shot がある時（ロックオン。演出の向く点を追う時と騎乗中は
// nullptr で前のまま）は、c-880340 の規則：近いほど追うならしを長く・回る速さの上限を低くし、見下ろしを近さで混ぜ、
// 隠れている間は向きを保ち、現れた・切り替えた後はゆっくり向き直す。さらに c-0b0373 の二人の構図：線から外した向きへ
// 回り、対象が画面の遊びの中にある間は回らない。
void TrackTarget(Player& player, const CameraLimits& limits, Vec3 targetPoint, float dt, const LockShot* shot) {
    const Vec3& pivot = player.cameraPivot;
    const float offsetX = targetPoint.x - pivot.x;
    const float offsetZ = targetPoint.z - pivot.z;
    const float flatDistance = std::hypot(offsetX, offsetZ);
    const float lineYaw = std::atan2(offsetX, offsetZ);
    const float aimYaw = shot != nullptr ? ComposedYaw(player, pivot, lineYaw, *shot, targetPoint) : lineYaw;
    float yawSeconds = player.lockYawSeconds;
    float yawMaxSpeed = player.lockYawMaxSpeed;
    float basePitch = player.lockPitch;
    float minPitch = limits.minPitch;
    if (shot != nullptr) {
        const float closeness =
            1.0f - SmoothStep(player.lockTurnNearDistance, player.lockTurnFarDistance, flatDistance);
        yawSeconds = Lerp(player.lockYawSeconds, player.lockYawSecondsNear, closeness);
        yawMaxSpeed = Lerp(player.lockYawMaxSpeed, player.lockYawMaxSpeedNear, closeness);
        basePitch = Lerp(player.lockPitchFar, player.lockPitchNear, player.lockNearness);
        minPitch = std::max(minPitch, player.lockMinPitch);
        if (player.lockReacquiring) {
            // 向き直しの間は、遅い方を使う。構図の向き（遊びの中なら、いまの向き）に着いたら普段の追いへ戻す。
            yawSeconds = std::max(yawSeconds, player.lockReacquireSeconds);
            yawMaxSpeed = std::min(yawMaxSpeed, player.lockReacquireMaxSpeed);
            const float error = std::abs(std::remainder(aimYaw - player.cameraYaw, kTau));
            if (flatDistance > kMinimumAimDistance && error < kReacquireDoneRadians)
                player.lockReacquiring = false;
        }
    }
    if (flatDistance > kMinimumAimDistance)
        player.cameraYaw = SmoothDampAngle(player.cameraYaw, aimYaw, player.cameraYawVelocity, yawSeconds,
                                           yawMaxSpeed * kRadiansPerDegree, dt);
    const float elevation = std::atan2(targetPoint.y - pivot.y, flatDistance + player.cameraDistance);
    const float wantedPitch =
        std::clamp(basePitch * kRadiansPerDegree - elevation * player.lockPitchFollow,
                   std::min(minPitch, limits.maxPitch) * kRadiansPerDegree, limits.maxPitch * kRadiansPerDegree);
    player.cameraPitchNow = SmoothDamp(player.cameraPitchNow, wantedPitch, player.cameraPitchVelocity,
                                       player.lockPitchSeconds, kNoSpeedLimit, dt);
}

// 自由視点：視点の入力をそのまま角度に足す（ならさない。マウスに遅れると酔う）。
// 見上げ・見下ろしが限度の外にある間（騎乗の要求が終わって限度が狭まった直後）は、一度に戻さず releaseSeconds で
// 限度へ寄せる。入力で外へ広げることはしない。限度の内では今までどおり。
// 戻り値は、このフレームに視点の入力があったか（c-895d0b：自由視点の自動の動きを止める）。
bool FreeLook(HIKARI::WorldView& world, Player& player, const CameraLimits& limits, float dt) {
    const float minPitch = limits.minPitch * kRadiansPerDegree;
    const float maxPitch = limits.maxPitch * kRadiansPerDegree;
    const float pitch = player.cameraPitchNow;
    const bool inside = pitch >= minPitch && pitch <= maxPitch;
    player.cameraYawVelocity = 0.0f;
    if (inside)
        player.cameraPitchVelocity = 0.0f;
    const auto input = world.GetInput();
    HIKARI::GameProjectInputActionState look{};
    bool looked = false;
    if (input.GetAction("Gameplay.Look", look) && std::isfinite(look.x) && std::isfinite(look.y)) {
        // マウスは動かした画素数、スティックは倒した量（−1〜1）で来る。
        const bool gamepad = input.GetLastActiveDevice() == HIKARI::GameProjectInputDevice::Gamepad;
        const float yawStep = gamepad ? player.cameraStickYawSpeed * dt : player.cameraMouseSensitivity;
        const float pitchStep = gamepad ? player.cameraStickPitchSpeed * dt : player.cameraMouseSensitivity;
        // 右へ動かすと右を向く（yaw は減る）。下へ動かすと見下ろす。
        player.cameraYaw = std::remainder(player.cameraYaw - look.x * yawStep * kRadiansPerDegree, kTau);
        player.cameraPitchNow = std::clamp(pitch + look.y * pitchStep * kRadiansPerDegree, std::min(minPitch, pitch),
                                           std::max(maxPitch, pitch));
        const float amount = std::hypot(look.x, look.y);
        looked = gamepad ? amount > kLookStickThreshold : amount > 0.0f;
    }
    if (inside)
        return looked;
    const float limit = std::clamp(player.cameraPitchNow, minPitch, maxPitch);
    player.cameraPitchNow = SmoothDamp(player.cameraPitchNow, limit, player.cameraPitchVelocity,
                                       player.cameraReleaseSeconds, kNoSpeedLimit, dt);
    return looked;
}

// 背中側へ戻す（c-895d0b）：移動の入力があり、視点の入力が freeRecenterDelay 無い間、向きを進む向きへ回す。目標の速さは
// 差の角 ÷ freeRecenterSeconds（freeRecenterMaxSpeed まで）で、いまの速さを kRecenterRateSeconds でそこへ寄せる（出だし・
// 止まり際をならす）。後ろへ走る間（差が freeRecenterBackAngle より大きい）は目標を 0 にし、ボスが近い間は
// freeRecenterNearBossFade の分だけ弱める。進む向きを行き過ぎない。
void StepRecenter(Player& player, float dt) {
    if (!player.freeRecenterEnabled) {
        player.freeRecenterRate = 0.0f;
        player.freeRecenterRateVelocity = 0.0f;
        return;
    }
    const float push = std::min(1.0f, std::hypot(player.moveInput.x, player.moveInput.z));
    float gap = 0.0f;
    float wanted = 0.0f;
    if (push > kRecenterInputThreshold && player.cameraLookIdleSeconds >= player.freeRecenterDelay) {
        gap = std::remainder(std::atan2(player.moveInput.x, player.moveInput.z) - player.cameraYaw, kTau);
        const float back = player.freeRecenterBackAngle * kRadiansPerDegree;
        const float weight =
            1.0f - SmoothStep(back - kRecenterBackFadeDegrees * kRadiansPerDegree, back, std::abs(gap));
        const float maxSpeed = player.freeRecenterMaxSpeed * kRadiansPerDegree;
        // ならしが 0 以下（シーンに直接書いた値）なら、上限の速さで回す。
        const float speed =
            player.freeRecenterSeconds > 0.0f ? gap / player.freeRecenterSeconds : std::copysign(maxSpeed, gap);
        // ボスが近い間は弱める（ロックせずにボスの周りを横へ動く時、カメラがボスを画面の外へ回さないように）。近さの量は
        // 前のフレームの値（StepBossAware はこの後に進める。ならしてあるので 1 フレームの遅れは見えない）。
        const float nearBoss = std::clamp(player.freeBossAware * player.freeRecenterNearBossFade, 0.0f, 1.0f);
        wanted = std::clamp(speed * weight * push * (1.0f - nearBoss), -maxSpeed, maxSpeed);
    }
    player.freeRecenterRate = SmoothDamp(player.freeRecenterRate, wanted, player.freeRecenterRateVelocity,
                                         kRecenterRateSeconds, kNoSpeedLimit, dt);
    float step = player.freeRecenterRate * dt;
    if (wanted != 0.0f && step * gap > 0.0f && std::abs(step) > std::abs(gap))
        step = gap;
    player.cameraYaw += step;
}

// 見下ろしを戻す（c-895d0b）：視点の入力が freePitchReturnDelay 無かったら、見下ろしを cameraPitch へならして戻す。
// 限度の外にある間（騎乗の後）は FreeLook が限度へ寄せているので、重ねない。
void StepPitchReturn(Player& player, const CameraLimits& limits, float dt) {
    const float minPitch = limits.minPitch * kRadiansPerDegree;
    const float maxPitch = limits.maxPitch * kRadiansPerDegree;
    const float pitch = player.cameraPitchNow;
    if (!player.freePitchReturnEnabled || player.cameraLookIdleSeconds < player.freePitchReturnDelay ||
        pitch < minPitch || pitch > maxPitch) {
        player.freePitchReturnVelocity = 0.0f;
        return;
    }
    const float home = std::clamp(player.cameraPitch * kRadiansPerDegree, minPitch, maxPitch);
    player.cameraPitchNow = SmoothDamp(pitch, home, player.freePitchReturnVelocity, player.freePitchReturnSeconds,
                                       player.freePitchReturnMaxSpeed * kRadiansPerDegree, dt);
}

// 背中側へ戻す・見下ろしを戻すを、ならさずにすぐ止める（視点の入力が来た・ロックの押しで戻し始めた・自由視点でない）。
void StopFreeAuto(Player& player) {
    player.freeRecenterRate = 0.0f;
    player.freeRecenterRateVelocity = 0.0f;
    player.freePitchReturnVelocity = 0.0f;
}

// 自由視点の自動の動き（c-895d0b）。FreeLook の後に呼ぶ。looked はこのフレームに視点の入力があったか、resetRequested は
// ロックする相手が無い時にロックを押したか。視点の入力があれば、どれもすぐやめる（戻す間も打ち切る）。
// ロックの押しで戻す間は、戻し始めた向き・見下ろしから、体の向きの後ろと cameraPitch へ freeLockResetSeconds で
// なめらかに（出だしと止まり際をゆっくり）回す。戻す先は押した時の体の向き（戻す間に体が回っても追わない）。
void StepFreeAuto(Player& player, const CameraLimits& limits, bool looked, bool resetRequested, float dt) {
    if (looked) {
        player.cameraResetting = false;
        StopFreeAuto(player);
        return;
    }
    if (resetRequested && player.freeLockResetSeconds > 0.0f) {
        player.cameraResetting = true;
        player.cameraResetElapsed = 0.0f;
        player.cameraResetFromYaw = player.cameraYaw;
        player.cameraResetFromPitch = player.cameraPitchNow;
        player.cameraResetToYaw = std::atan2(player.facing.x, player.facing.z);
        StopFreeAuto(player);
    }
    if (player.cameraResetting) {
        player.cameraResetElapsed += dt;
        const float t = SmoothStep(0.0f, player.freeLockResetSeconds, player.cameraResetElapsed);
        const float toPitch = std::clamp(player.cameraPitch, limits.minPitch, limits.maxPitch) * kRadiansPerDegree;
        player.cameraYaw =
            player.cameraResetFromYaw + std::remainder(player.cameraResetToYaw - player.cameraResetFromYaw, kTau) * t;
        player.cameraPitchNow = Lerp(player.cameraResetFromPitch, toPitch, t);
        if (player.cameraResetElapsed >= player.freeLockResetSeconds)
            player.cameraResetting = false;
        return;
    }
    StepRecenter(player, dt);
    StepPitchReturn(player, limits, dt);
}

// ボスが近い（c-895d0b）：ボス（lockTarget）との水平の距離から近さの量（0〜1）を決め、freeBossAwareSeconds でならす。
// 量は、外部の要求（騎乗）の間は 0 へ戻し、hold の間（ロック中・演出の間・自由視点で視点を動かしている間）は止める
// （勝手に動かない。演出の受け渡しも前のまま）。効き目はロックの重みの分だけ抜くので、ロックへ入る・切る間はロックの
// 見せ方となめらかに混ざり、ロック中に量を止めておくことで、ロックの見せ方に余分な山が出ない。
void StepBossAware(Player& player, bool requested, bool hold, Vec3 body, float dt) {
    if (hold && !requested) {
        player.freeBossAwareVelocity = 0.0f;
        return;
    }
    float wanted = 0.0f;
    const auto boss = HIKARI::Extend::ObjectOf(player.lockTarget);
    HIKARI::GameProjectTransform transform{};
    if (!requested && boss.IsValid() && boss.GetWorldTransform(transform)) {
        const float flatDistance = std::hypot(transform.position.x - body.x, transform.position.z - body.z);
        wanted = 1.0f - SmoothStep(player.freeBossAwareFullDistance, player.freeBossAwareDistance, flatDistance);
    }
    player.freeBossAware = SmoothDamp(player.freeBossAware, wanted, player.freeBossAwareVelocity,
                                      player.freeBossAwareSeconds, kNoSpeedLimit, dt);
}

// 演出のカメラの姿勢と、ゲームのカメラの姿勢を混ぜる（位置は直線、見る向きは向きで、画角は直線。重み 1 でゲーム）。
void BlendCinematic(HIKARI::GameProjectCameraPose& pose, const PlayerCinematicRequest& cinematic) {
    const float w = std::clamp(cinematic.gameWeight, 0.0f, 1.0f);
    if (w >= 1.0f)
        return;
    const auto mix = [](Vec3 a, Vec3 b, float t) {
        return Vec3{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
    };
    const auto unit = [](Vec3 v, Vec3 fallback) {
        const float length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
        return length > 1.0e-5f ? Vec3{v.x / length, v.y / length, v.z / length} : fallback;
    };
    const Vec3 game =
        unit({pose.target.x - pose.eye.x, pose.target.y - pose.eye.y, pose.target.z - pose.eye.z}, {0.0f, 0.0f, 1.0f});
    const Vec3 film = unit({cinematic.target.x - cinematic.eye.x, cinematic.target.y - cinematic.eye.y,
                            cinematic.target.z - cinematic.eye.z},
                           game);
    const Vec3 eye = mix(cinematic.eye, pose.eye, w);
    const Vec3 view = unit(mix(film, game, w), game);
    pose.eye = eye;
    pose.target = {eye.x + view.x * kLookDistance, eye.y + view.y * kLookDistance, eye.z + view.z * kLookDistance};
    pose.up = unit(mix({0.0f, 1.0f, 0.0f}, pose.up, w), {0.0f, 1.0f, 0.0f});
    pose.verticalFovRadians = cinematic.fovRadians + (pose.verticalFovRadians - cinematic.fovRadians) * w;
}

bool Settled(float now, float target) { return std::abs(now - target) <= kShapeSettleEpsilon; }

// 見せ方（距離・画角・視点の下限・傾き・見下ろし）を目標へならす。要求が一度も無い間と、戻り切った後は Player の値
// そのまま（ならさない。エディタで Player の値を変えるとすぐ効く）。
void StepShape(Player& player, const CameraLimits& limits, float dt) {
    PlayerCameraShape target = limits.shape;
    if (target.fovRadians <= 0.0f)
        target.fovRadians = player.cameraFovRadians;
    PlayerCameraShape& now = player.cameraShape;
    PlayerCameraShape& velocity = player.cameraShapeVelocity;
    if (!limits.requested && !player.cameraShaped) {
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
    player.cameraShaped = limits.requested || !settled;
    if (!player.cameraShaped) {
        now = target;
        velocity = {};
    }
}

// カメラがよけない物（c-f7a9d2）：プレイヤー自身・ボス（lockTarget）・いまロックしている物・ロックの候補（ボスの部位）。
// 物理の層は、この作品の当たり形がみな既定の層（1）で分けられないので、当たった物で見分ける。
bool PassesThrough(const Player& player, uint64_t self, uint64_t handle) {
    if (handle == self || handle == player.lockTargetHandle.value)
        return true;
    const auto boss = HIKARI::Extend::ObjectOf(player.lockTarget);
    if (boss.IsValid() && boss.GetHandle().value == handle)
        return true;
    for (size_t i = 0; i < player.lockCandidateCount; ++i) {
        if (player.lockCandidates[i].value == handle)
            return true;
    }
    return false;
}

// 球を from から direction（単位ベクトル）へ reach まで投げ、最初に当たった所の kCollisionPadding 手前までの長さ（当たら
// なければ reach）。触発体は当たりにしない。よけない物に当たったら、その物を除いて、その所から先を投げ直す（一度に除ける
// のは一つなので）。
float CastCamera(const HIKARI::PhysicsQueryView& queries, const Player& player, uint64_t self, Vec3 from,
                 Vec3 direction, float reach, float radius, uint64_t& outHit) {
    HIKARI::GameProjectPhysicsShapeCastQuery query{};
    query.shape.type = HIKARI::GameProjectPhysicsShapeType::Sphere;
    query.shape.radius = radius;
    query.startPosition = from;
    query.direction = direction;
    query.maxDistance = reach;
    query.filter.ignoredObjectHandle = self;
    query.filter.includeTriggers = 0;
    float travelled = 0.0f;
    for (int i = 0; i < kCollisionCastTries && query.maxDistance > kCollisionMinimumReach; ++i) {
        HIKARI::GameProjectPhysicsHit hit{};
        if (!queries.ShapeCast(query, hit) || !std::isfinite(hit.distance))
            return reach;
        travelled += std::clamp(hit.distance, 0.0f, query.maxDistance);
        if (!PassesThrough(player, self, hit.objectHandle)) {
            outHit = hit.objectHandle;
            return std::max(0.0f, travelled - kCollisionPadding);
        }
        query.startPosition = {from.x + direction.x * travelled, from.y + direction.y * travelled,
                               from.z + direction.z * travelled};
        query.maxDistance = reach - travelled;
        query.filter.ignoredObjectHandle = hit.objectHandle;
    }
    return reach;
}

// 縮める長さを、当たりから決まる長さ wanted へならす。縮める（近づく）時は cameraCollisionInSeconds で速く、戻る時は
// cameraCollisionReturnSeconds でゆっくり。ならしの間も、当たった所より球の半径の kCollisionDeepShare 分より奥へは
// 行かせない。当たりが無くなって十分戻ったら、ちょうど 0 にする。full は縮める前の長さ（縮める長さの上限）。
float StepCut(const Player& player, float cut, float& velocity, float wanted, float full, float dt) {
    const float seconds = wanted > cut ? player.cameraCollisionInSeconds : player.cameraCollisionReturnSeconds;
    cut = SmoothDamp(cut, wanted, velocity, seconds, kNoSpeedLimit, dt);
    const float deepest = wanted - player.cameraCollisionRadius * kCollisionDeepShare;
    if (cut < deepest) {
        cut = deepest;
        velocity = std::max(velocity, 0.0f);
    }
    if (cut <= 0.0f || (wanted <= 0.0f && cut < kCollisionSettleMeters)) {
        velocity = 0.0f;
        return 0.0f;
    }
    return std::min(cut, full);
}

// 壁・岩・地形へ潜らない（c-f7a9d2）。体の上の軸 base から、ずらした軸 axis（肩越し・ロックの上げ）へ、そこから視点の
// 向き back（単位ベクトル）へ distance、半径 cameraCollisionRadius の球を投げ、当たったら手前で止める。軸のずらしを先に
// 確かめるのは、壁に肩を付けて立った時、ずらした軸が壁の中に入り、そこから投げると当たりが分からないため。視点への
// 球は、当たりで決まる（ならす前の）軸から投げる（ならしの途中の軸は面に近すぎ、球が初めから面に重なって、距離が 0 に
// 落ちるため）。縮めるのは長さだけ（ずらしの割合と、軸から視点までの距離）で、見る向きは変えない。縮める長さが 0 の
// 間は、axis も距離も前と同じ値のまま。axis を縮めた所へ動かし、軸から視点までの距離を返す。
float AvoidWalls(HIKARI::WorldView& world, uint64_t self, Player& player, Vec3 base, Vec3 back, float distance,
                 float dt, Vec3& axis) {
    player.cameraCollisionHit = 0u;
    const float radius = player.cameraCollisionRadius;
    if (radius <= 0.0f) {
        player.cameraCollisionOffsetCut = player.cameraCollisionOffsetVelocity = 0.0f;
        player.cameraCollisionCut = player.cameraCollisionVelocity = 0.0f;
        player.cameraCollisionMicros = 0.0f;
        return distance;
    }
    const auto started = std::chrono::steady_clock::now();
    const HIKARI::PhysicsQueryView queries = world.GetPhysicsQueries();
    const Vec3 offset{axis.x - base.x, axis.y - base.y, axis.z - base.z};
    const float offsetLength = std::sqrt(offset.x * offset.x + offset.y * offset.y + offset.z * offset.z);
    float offsetSafe = offsetLength;
    Vec3 safeAxis = axis;
    if (offsetLength > kCollisionMinimumReach) {
        const Vec3 along{offset.x / offsetLength, offset.y / offsetLength, offset.z / offsetLength};
        offsetSafe = CastCamera(queries, player, self, base, along, offsetLength, radius, player.cameraCollisionHit);
        if (offsetSafe < offsetLength)
            safeAxis = {base.x + along.x * offsetSafe, base.y + along.y * offsetSafe, base.z + along.z * offsetSafe};
    }
    player.cameraCollisionOffsetCut =
        StepCut(player, player.cameraCollisionOffsetCut, player.cameraCollisionOffsetVelocity,
                offsetLength - offsetSafe, offsetLength, dt);
    float safe = distance;
    if (distance > kCollisionMinimumReach)
        safe = CastCamera(queries, player, self, safeAxis, back, distance, radius, player.cameraCollisionHit);
    player.cameraCollisionCut =
        StepCut(player, player.cameraCollisionCut, player.cameraCollisionVelocity, distance - safe, distance, dt);
    float used = player.cameraCollisionCut > 0.0f ? distance - player.cameraCollisionCut : distance;
    float share =
        player.cameraCollisionOffsetCut > 0.0f ? (offsetLength - player.cameraCollisionOffsetCut) / offsetLength : 1.0f;
    // 距離を縮めた割合で、軸のずらしも体へ寄せる（cameraCollisionPullAxis）。寄せた軸から視点の間は、まだ球を通して
    // いないので確かめ直し、当たればそこで止める（ならさない。潜らない方を先にする）。寄せた軸が、ずらしへ投げた球が
    // 触れずに通った所（当たりの手前）にある時だけ確かめる（それより先は面に近く、球が初めから重なって距離が 0 に落ちる）。
    if (player.cameraCollisionPullAxis && player.cameraCollisionCut > 0.0f && offsetLength > kCollisionMinimumReach) {
        const float pulled = used / distance;
        if (pulled < share) {
            share = pulled;
            const Vec3 pulledAxis{base.x + offset.x * share, base.y + offset.y * share, base.z + offset.z * share};
            if (share * offsetLength <= offsetSafe && used > kCollisionMinimumReach)
                used = std::min(
                    used, CastCamera(queries, player, self, pulledAxis, back, used, radius, player.cameraCollisionHit));
        }
    }
    if (share < 1.0f)
        axis = {base.x + offset.x * share, base.y + offset.y * share, base.z + offset.z * share};
    if (player.cameraTrace)
        player.cameraCollisionMicros =
            std::chrono::duration<float, std::micro>(std::chrono::steady_clock::now() - started).count();
    return used;
}

void Trace(HIKARI::WorldView& world, Player& player, Vec3 body, bool locked, Vec3 submittedEye, float distance,
           float fovRadians, float followSeconds, float dt) {
    HIKARI::GameProjectCameraPose pose{};
    if (!world.GetCamera().GetControlPose(pose))
        return;
    // eye・target は前のフレームに解決した姿勢（補正を含む）。後ろの値（距離・画角・傾き・見下ろし・水平に追うならし・角度）
    // は、このフレームの姿勢を作った時の値。modifier は、前のフレームに出した視点から補正（揺れなど）で動いた長さ (m)。
    // lockNear・lockAmount・reacquire・hidden は、ロックの見せ方（c-880340）の近さ・重み・向き直しの間・対象が隠れているか。
    // lockTarget・marker はロックの対象と、出した印の位置（1920×1080 の画面の画素。出していない時は負）。
    // side・shot・move は二人の構図（c-0b0373）の、プレイヤーの側・線から外す角（度）・移動の前の向き（度）。
    // depthLag・rush・rushSpeed は c-be1040 の前後の遅れ (m)・突っ込みの引きの量（0〜1）・ボスの近づく速さ (m/s)。
    // lookIdle・recenter・aware・reset は c-895d0b の、最後の視点の入力からの秒・背中側へ戻す速さ（度/s）・ボスの近さの量
    // （0〜1。効き目はロックの重みの分だけ抜く）・ロックの押しで背中側へ戻している間か。
    // collide・offsetCut・wall・castUs は c-f7a9d2 の、軸から視点までの距離を壁で縮めた長さ (m)・軸のずらしを縮めた長さ (m)・
    // このフレームに当たった物（無ければ 0）・当たりを調べるのに掛かった時間 (µs)。distance は縮めた後の距離。
    // rendered は前のフレームに実際に描いた視点（エンジンの最後の安全処理＝Gameplay Camera の CameraFollow の当たりの後）。
    // eye との差が、エンジンがこちらの姿勢をさらに動かした長さ。
    HIKARI::GameProjectCameraPose rendered{};
    if (!world.GetCamera().GetRenderedPose(rendered))
        rendered.eye = pose.eye;
    char message[1200]{};
    std::snprintf(
        message, sizeof(message),
        "CameraTrace eye=(%.4f,%.4f,%.4f) target=(%.4f,%.4f,%.4f) player=(%.4f,%.4f,%.4f) locked=%d "
        "distance=%.4f fov=%.4f roll=%.4f lookDown=%.4f follow=%.4f pitch=%.4f yaw=%.4f dt=%.5f modifier=%.5f "
        "lockNear=%.3f lockAmount=%.3f reacquire=%d lockTarget=%llu marker=(%.1f,%.1f) side=%.3f shot=%.2f "
        "move=%.3f depthLag=%.4f rush=%.3f rushSpeed=%.2f lookIdle=%.3f recenter=%.3f aware=%.4f reset=%d "
        "collide=%.4f offsetCut=%.4f wall=%llu castUs=%.2f rendered=(%.4f,%.4f,%.4f)",
        static_cast<double>(pose.eye.x), static_cast<double>(pose.eye.y), static_cast<double>(pose.eye.z),
        static_cast<double>(pose.target.x), static_cast<double>(pose.target.y), static_cast<double>(pose.target.z),
        static_cast<double>(body.x), static_cast<double>(body.y), static_cast<double>(body.z), static_cast<int>(locked),
        static_cast<double>(distance), static_cast<double>(fovRadians / kRadiansPerDegree),
        static_cast<double>(player.cameraShape.rollRadians / kRadiansPerDegree),
        static_cast<double>(player.cameraShape.lookDownRadians / kRadiansPerDegree), static_cast<double>(followSeconds),
        static_cast<double>(player.cameraPitchNow / kRadiansPerDegree),
        static_cast<double>(player.cameraYaw / kRadiansPerDegree), static_cast<double>(dt),
        static_cast<double>(std::hypot(pose.eye.x - player.cameraTraceEye.x, pose.eye.y - player.cameraTraceEye.y,
                                       pose.eye.z - player.cameraTraceEye.z)),
        static_cast<double>(player.lockNearness), static_cast<double>(player.lockAmount),
        static_cast<int>(player.lockReacquiring), static_cast<unsigned long long>(player.lockTargetHandle.value),
        static_cast<double>(player.lockMarkerX), static_cast<double>(player.lockMarkerY),
        static_cast<double>(player.lockSide),
        static_cast<double>(Lerp(player.lockShotAngleFar, player.lockShotAngleNear, player.lockNearness)),
        static_cast<double>(std::atan2(player.moveForward.x, player.moveForward.z) / kRadiansPerDegree),
        static_cast<double>(player.cameraDepthLag), static_cast<double>(player.lockRushAmount),
        static_cast<double>(player.lockRushSpeed), static_cast<double>(player.cameraLookIdleSeconds),
        static_cast<double>(player.freeRecenterRate / kRadiansPerDegree), static_cast<double>(player.freeBossAware),
        static_cast<int>(player.cameraResetting), static_cast<double>(player.cameraCollisionCut),
        static_cast<double>(player.cameraCollisionOffsetCut),
        static_cast<unsigned long long>(player.cameraCollisionHit), static_cast<double>(player.cameraCollisionMicros),
        static_cast<double>(rendered.eye.x), static_cast<double>(rendered.eye.y), static_cast<double>(rendered.eye.z));
    HIKARI::WriteProjectLog(HIKARI::GameProjectLogLevel::Info, "PlayerCamera", message);
    player.cameraTraceEye = submittedEye;
}

// ロックの印（c-880340）：見る点に小さいひし形（縁取り付き）を出す。画面の大きさ・縦横比は直前に描けた画面の
// 写し（TryGetViewSnapshot）から、姿勢と画角はこのフレームに出した値を使う（写しの姿勢は 1 フレーム遅れるので、
// 回っている間に印が対象からずれないように）。写しが無い時は 1920×1080 とみなす。
// 出した印の位置（1920×1080 の画面の画素）は player.lockMarkerX・Y（出していない時は負。確かめの記録用）。
void DrawLockMarker(HIKARI::WorldView& world, Player& player, const HIKARI::GameProjectCameraPose& pose, bool show,
                    Vec3 point) {
    constexpr uint64_t kMarkerEdgeId = 0x5444325010ull;
    constexpr uint64_t kMarkerId = 0x5444325011ull;
    constexpr int kMarkerOrder = 50;
    constexpr float kReferenceWidth = 1920.0f;
    constexpr float kReferenceHeight = 1080.0f;
    constexpr float kEdgePixels = 3.0f;
    player.lockMarkerX = player.lockMarkerY = -1.0f;
    if (!show || player.lockMarkerOpacity <= 0.0f || player.lockMarkerSize <= 0.0f)
        return;
    HIKARI::GameProjectCameraViewSnapshot snapshot{};
    if (!world.GetCamera().TryGetViewSnapshot(snapshot) || snapshot.uiLogicalWidth == 0u ||
        snapshot.uiLogicalHeight == 0u) {
        snapshot = {};
        snapshot.aspectRatio = kReferenceWidth / kReferenceHeight;
        snapshot.uiLogicalWidth = static_cast<uint32_t>(kReferenceWidth);
        snapshot.uiLogicalHeight = static_cast<uint32_t>(kReferenceHeight);
        snapshot.sceneContentLogical = {0.0f, 0.0f, kReferenceWidth, kReferenceHeight};
    }
    snapshot.pose.eye = pose.eye;
    snapshot.pose.target = pose.target;
    snapshot.pose.up = pose.up;
    snapshot.lens.verticalFovRadians = pose.verticalFovRadians;
    HIKARI::GameProjectWorldToScreenResult screen{};
    if (!HIKARI::ProjectWorldToScreen(snapshot, point, HIKARI::GameProjectScreenCoordinateSpace::UiLogicalPixels,
                                      screen) ||
        (screen.flags & HIKARI::GameProjectWorldToScreenFlags(HIKARI::GameProjectWorldToScreenFlag::InFront)) == 0u)
        return;
    HIKARI::GameProjectUiCanvasFit fit{};
    float x = 0.0f;
    float y = 0.0f;
    if (!HIKARI::ResolveGameProjectUiCanvasFit(snapshot.uiLogicalWidth, snapshot.uiLogicalHeight, kReferenceWidth,
                                               kReferenceHeight, fit) ||
        !HIKARI::ProjectGameUiScreenPointToCanvas(fit, screen.x, screen.y, x, y))
        return;
    player.lockMarkerX = x;
    player.lockMarkerY = y;
    const auto diamond = [&](uint64_t id, int order, float size, HIKARI::GameProjectFloat3 color, float opacity) {
        HIKARI::GameProjectUiSpriteRequest request{};
        request.sourceId = id;
        request.order = order;
        request.x = x;
        request.y = y;
        request.width = size;
        request.height = size;
        request.pivotX = 0.5f;
        request.pivotY = 0.5f;
        request.rotationRadians = 0.25f * VectorMath::kPi;
        request.tint = {color.x, color.y, color.z, opacity};
        world.GetUi().SubmitSprite("generated://solid/ffffffff", request);
    };
    const float size = player.lockMarkerSize;
    diamond(kMarkerEdgeId, kMarkerOrder, size + kEdgePixels, {0.05f, 0.04f, 0.04f}, player.lockMarkerOpacity * 0.6f);
    const HIKARI::Color color = player.lockMarkerColor;
    diamond(kMarkerId, kMarkerOrder + 1, size, {color.r, color.g, color.b}, player.lockMarkerOpacity);
}

} // namespace

void PlayerCamera::Update(HIKARI::WorldView& world, HIKARI::ObjectView object, Player& player, float dt, float alpha) {
    const CameraLimits limits = TakeLimits(player);
    // ロックする相手が無い時のロックの押し（c-895d0b）。自由視点でない間に来たものも、ここで消す（後へ残さない）。
    const bool resetRequested = std::exchange(player.cameraResetRequested, false);
    const auto camera = HIKARI::Extend::ObjectOf(player.camera);
    HIKARI::GameProjectTransform body{};
    if (!camera.IsValid() || !object.GetWorldTransform(body)) {
        player.cameraAccepted = false;
        return;
    }
    dt = std::clamp(dt, 0.0f, kMaximumStep);
    // 体は描かれる位置（tick の間の補間）で追う。tick ごとの段の位置で追うと、描画が tick より速い時にカメラががくつく。
    body.position = PlayerRules::PresentedPosition(player, body.position, alpha);
    const Vec3 goal{body.position.x, body.position.y + player.cameraPivotHeight, body.position.z};
    if (!player.cameraReady)
        Start(world, camera, player, goal);
    FollowPivot(player, limits, goal, dt);
    Vec3 targetPoint{};
    const bool locked = LockPoint(world, player, targetPoint);
    if (locked) {
        NoteLockJump(player, targetPoint);
    } else {
        player.lockPointKnown = false;
        player.lockReacquiring = false;
        player.lockTargetLast = {};
    }
    // 距離に合わせた見せ方と二人の構図（騎乗などの外部の要求がある間は使わない＝要求の見せ方のまま）。
    const bool composing = locked && !limits.requested;
    LockFraming framing = StepLockFraming(
        player, composing, std::hypot(targetPoint.x - body.position.x, targetPoint.z - body.position.z), dt);
    StepLockRush(player, composing, body.position, targetPoint, dt, framing);
    Vec3 lineForward{};
    const bool hasLine = locked && LineForward(body.position, targetPoint, lineForward);
    StepLockSide(player, composing, hasLine, lineForward, dt);
    // 肩越しのずらしは、ロックの重みに合わせて、プレイヤーが立つ側へ寄せる（側が反対なら、ずらしも反対）。
    const float sideOffset =
        Lerp(player.cameraSideOffset, -std::abs(player.cameraSideOffset) * player.lockSide, player.lockAmount);
    bool looked = false;
    if (composing) {
        const LockShot shot =
            MakeLockShot(world, player, sideOffset, std::max(0.1f, limits.shape.distance + framing.distanceAdd));
        TrackTarget(player, limits, targetPoint, dt, &shot);
    } else if (locked) {
        // 騎乗などの外部の要求がある間は、前の追い方のまま（筋斗雲のカメラを変えない）。
        TrackTarget(player, limits, targetPoint, dt, nullptr);
    } else if (player.cinematicPending) {
        // 演出の間は、ゲームのカメラを演出の向く点へ向けておく（戻った時にそちらを見ている）。
        TrackTarget(player, limits, player.cinematic.focus, dt, nullptr);
    } else {
        looked = FreeLook(world, player, limits, dt);
    }
    // 自由視点の自動の動き（c-895d0b）。ロック中・演出・騎乗の間はしない（視点の入力を待つ秒も、その間は数え直す。
    // ロックを切った直後・演出の後に、すぐ回り出さないように）。
    const bool freeAuto = !locked && !player.cinematicPending && !limits.requested;
    player.cameraLookIdleSeconds = freeAuto && !looked ? player.cameraLookIdleSeconds + dt : 0.0f;
    if (freeAuto) {
        StepFreeAuto(player, limits, looked, resetRequested, dt);
    } else {
        player.cameraResetting = false;
        StopFreeAuto(player);
    }
    StepBossAware(player, limits.requested,
                  locked || player.cinematicPending ||
                      (freeAuto && player.cameraLookIdleSeconds < kLookActiveHoldSeconds),
                  body.position, dt);
    StepMoveForward(player, composing, hasLine, lineForward);
    StepShape(player, limits, dt);
    const PlayerCameraShape& shape = player.cameraShape;

    // ボスが近い時の引きと見下ろし（c-895d0b）。ロックの重みの分だけ抜く（ロック中はロックの見せ方だけ）。見下ろしは、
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
    float distance = std::max(0.1f, shape.distance + framing.distanceAdd + aware * player.freeBossAwarePullBack);
    if (pitchSin < 0.0f)
        distance = std::min(distance, std::max(0.0f, shape.eyeFloor) / -pitchSin);
    // 視点と注視点を同じだけ横へずらす（プレイヤーが画面の中心から少し外れ、見ている向きは変わらない）。
    // ロック中は軸を少し上げる（framing.rise。近い時に大きいボスを見上げやすく）。
    Vec3 axis{player.cameraPivot.x + right.x * sideOffset, player.cameraPivot.y + framing.rise,
              player.cameraPivot.z + right.z * sideOffset};
    // 壁・岩・地形へ潜らない（c-f7a9d2）：ずらしと距離を、当たった所の手前まで縮める（何も無い所ではそのまま）。
    // 二人の構図（MakeLockShot）は縮める前のずらし・距離で決める（壁で縮めた分が向きの判断へ戻って、回り出さないように）。
    distance = AvoidWalls(world, object.GetHandle().value, player, player.cameraPivot,
                          {-forward.x, -forward.y, -forward.z}, distance, dt, axis);
    const Vec3 eye{axis.x - forward.x * distance, axis.y - forward.y * distance, axis.z - forward.z * distance};
    // 見せるだけの見下ろし：視点はそのまま、見る向きだけ下げる（プレイヤーが画面の少し上へ寄り、進む先が見える）。
    // ロック中の見上げ（framing.lookUp）も同じ仕組みで、見る向きだけ上げる（プレイヤーが画面の下の方に残る）。
    const float viewPitch = orbitPitch + shape.lookDownRadians - framing.lookUp;
    Vec3 view = forward;
    Vec3 from = axis;
    float reach = kLookDistance;
    if (shape.lookDownRadians != 0.0f || framing.lookUp != 0.0f) {
        view = {flatForward.x * std::cos(viewPitch), -std::sin(viewPitch), flatForward.z * std::cos(viewPitch)};
        from = eye;
        reach = distance + kLookDistance;
    }
    HIKARI::GameProjectCameraPoseRequest request{};
    request.cameraObjectHandle = camera.GetHandle().value;
    request.sourceId = kPoseSource;
    request.priority = kPosePriority;
    request.pose.eye = eye;
    request.pose.target = {from.x + view.x * reach, from.y + view.y * reach, from.z + view.z * reach};
    request.pose.up = {0.0f, 1.0f, 0.0f};
    if (shape.rollRadians != 0.0f) {
        // 見ている向きに直交する上を、右へ傾ける（右へ旋回すると右へ傾く）。
        const float rollCos = std::cos(shape.rollRadians);
        const float rollSin = std::sin(shape.rollRadians);
        const Vec3 viewUp{flatForward.x * std::sin(viewPitch), std::cos(viewPitch),
                          flatForward.z * std::sin(viewPitch)};
        request.pose.up = {viewUp.x * rollCos + right.x * rollSin, viewUp.y * rollCos,
                           viewUp.z * rollCos + right.z * rollSin};
    }
    request.pose.verticalFovRadians = shape.fovRadians + limits.fovKickRadians;
    // 演出のカメラ（ボスの登場）：ゲームのカメラの姿勢と重みで混ぜる。最後は重み 1 で、切れ目なくゲームのカメラへ戻る。
    // 演出の間（混ぜている間・入力を止めている間）は、ロックの印を出さない。
    const bool cinematic = player.cinematicPending || player.cinematicHold > 0;
    if (player.cinematicPending) {
        BlendCinematic(request.pose, player.cinematic);
        player.cinematicPending = false;
    }
    player.cameraAccepted = world.GetCamera().SubmitPose(request);
    DrawLockMarker(world, player, request.pose, locked && !cinematic, targetPoint);
    if (player.cameraTrace)
        Trace(world, player, body.position, locked, eye, distance, request.pose.verticalFovRadians,
              limits.followSeconds, dt);
}

} // namespace Project_TD2_2
