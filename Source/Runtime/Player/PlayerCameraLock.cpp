#include "PlayerCameraInternal.h"

#include <algorithm>
#include <cmath>

#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Game/Ui.h"
#include "HIKARI/Project/UiView.h"
#include "../Common/UiLayout.h"
#include "PlayerRules.h"

// ロックオン中のカメラ：見る点、距離に合わせた見せ方、二人の構図、ボスの突っ込み、対象を追う向き、ロックの印。
namespace Project_TD2_2::PlayerCameraDetail {
namespace {

using VectorMath::kRadiansPerDegree;
using VectorMath::kTau;
using VectorMath::Lerp;

// 対象がほぼ真上・真下にいる間は水平の向きが決まらないので、これより近い間は向きを変えない (m)。
constexpr float kMinimumAimDistance = 0.3f;
// 画面の縦横比が分からない時（描けた画面の写しが無い時）の値。
constexpr float kReferenceAspect = 16.0f / 9.0f;
// 横への入力として数える倒し量（斜めの前進でも側が移らないように、半分より倒した時だけ）。
constexpr float kSideInputThreshold = 0.5f;
// ロックの重みがこれより小さくなったら、側を肩越しのずらしの側へ戻す（次にロックした時はそこから始める）。
constexpr float kLockSideResetAmount = 0.01f;
// 対象がカメラのこれより手前（m）にある時は、画面の外として扱う。
constexpr float kMinimumShotDepth = 0.1f;
// 画面の横の半分の画角の tan の下限（0 で割らないため）。
constexpr float kMinimumTanHalfWidth = 1.0e-3f;
// 構図の遊びで残すずれがこれより小さい時は、遊びの割合を計算しない（0 で割らないため）。
constexpr float kMinimumDriftSize = 1.0e-6f;
// 移動の前を対象へ向けるのは、カメラの向きと対象の向きの差がこの角（度）より小さい間。差が大きい（ロックした直後に
// 対象が後ろにいて、カメラがまだ回っている）間はカメラの向きのままにし、その間はなめらかに混ぜる。
constexpr float kMoveBasisTurnStartDegrees = 80.0f;
constexpr float kMoveBasisTurnEndDegrees = 140.0f;
// 構図のずらしの角・遊びが、この角（rad）より小さく残っていたら、向き直しの間を終える。
constexpr float kReacquireDoneRadians = 3.0f * kRadiansPerDegree;
// ボスの近づく速さをならす長さ（秒。tick ごとに段になる位置の差を、描画のフレームで均す）。
constexpr float kRushSpeedSmoothSeconds = 0.1f;
// ボスの突っ込みの、速さの幅（lockRushSpeedFull − lockRushSpeedMin）の下限 (m/s)。0 で割らないため。
constexpr float kRushSpanMinimum = 0.01f;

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
    return size - dead * (1.0f - SmoothstepBetween(dead, soft, size));
}

// 構図の向き（線から side × angle だけ外した向き）へ回る目標。対象の見る点が構図の位置から遊びの中にある間は、いまの
// 向きのまま。プレイヤーが右（side > 0）ならボスは左にいて、左へずれる（ずれ < 0）のがプレイヤーから離れる側。
// 遊びで残すずれの角は lockScreenDeadZoneMaxAngle まで（近い時に画面の少しのずれが大きな回り込みにならないように）。
float ComposedYaw(const Player& player, Vec3 pivot, float lineYaw, const LockShot& shot, Vec3 point) {
    const float wantedYaw = lineYaw - shot.side * shot.angle;
    const float error = std::remainder(wantedYaw - player.cameraYaw, kTau);
    const float drift = ScreenShare(pivot, player.cameraYaw, shot, point) - ScreenShare(pivot, wantedYaw, shot, point);
    const bool outward = drift * shot.side < 0.0f;
    const PlayerGiantLock& giant = player.giantLock;
    const float dead = giant.active ? (outward ? giant.deadZone : giant.deadZoneInner)
                                    : (outward ? player.lockScreenDeadZone : player.lockScreenDeadZoneInner);
    const float soft = giant.active ? giant.softZone : player.lockScreenSoftZone;
    const float size = std::abs(drift);
    float share = size > kMinimumDriftSize ? FollowShare(size, dead, soft) / size : 1.0f;
    const float maxLeft =
        (giant.active ? giant.deadZoneMaxAngle : player.lockScreenDeadZoneMaxAngle) * kRadiansPerDegree;
    if (std::abs(error) > maxLeft)
        share = std::max(share, 1.0f - maxLeft / std::abs(error));
    return player.cameraYaw + error * share;
}

// 向き直しの間は、遅い方を使う。構図の向き（遊びの中なら、いまの向き）に着いたら普段の追いへ戻す。
void StepReacquire(Player& player, float aimYaw, float flatDistance, float& yawSeconds, float& yawMaxSpeed) {
    yawSeconds = std::max(yawSeconds, player.lockReacquireSeconds);
    yawMaxSpeed = std::min(yawMaxSpeed, player.lockReacquireMaxSpeed);
    const float error = std::abs(std::remainder(aimYaw - player.cameraYaw, kTau));
    if (flatDistance > kMinimumAimDistance && error < kReacquireDoneRadians)
        player.lockReacquiring = false;
}

} // namespace

bool LockPoint(HIKARI::WorldView& world, const Player& player, Vec3& outPoint) {
    if (!player.lockedOn)
        return false;
    const auto target = world.FindObject(player.lockTargetHandle);
    HIKARI::GameProjectTransform transform{};
    if (!target.IsValid() || !target.GetWorldTransform(transform))
        return false;
    outPoint = PlayerRules::LockAimPoint(player, transform.position);
    // 大きい相手：カメラは相手の側が決めた点を向く（照準は物体の位置のまま）。
    if (player.giantLock.active)
        outPoint = player.giantLock.aimPoint;
    return true;
}

LockFraming StepLockFraming(Player& player, bool composing, float flatDistance, float dt) {
    if (composing) {
        const float nearness = 1.0f - SmoothstepBetween(player.lockNearDistance, player.lockFarDistance, flatDistance);
        player.lockNearness = SmoothDamp(player.lockNearness, nearness, player.lockNearnessVelocity,
                                         player.lockFramingSeconds, kNoSpeedLimit, dt);
    }
    player.lockAmount = SmoothDamp(player.lockAmount, composing ? 1.0f : 0.0f, player.lockAmountVelocity,
                                   player.lockFramingSeconds, kNoSpeedLimit, dt);
    const float n = player.lockNearness;
    const float w = player.lockAmount;
    LockFraming framing;
    if (player.giantLock.active) {
        const PlayerGiantLock& giant = player.giantLock;
        framing.distanceAdd = w * (giant.distance - player.cameraDistance);
        framing.rise = w * giant.rise;
        framing.lookUp = w * giant.lookUp * kRadiansPerDegree;
        return framing;
    }
    framing.distanceAdd =
        w * (Lerp(player.lockCameraDistanceFar, player.lockCameraDistanceNear, n) - player.cameraDistance);
    framing.rise = w * Lerp(player.lockPivotRiseFar, player.lockPivotRiseNear, n);
    framing.lookUp = w * Lerp(player.lockLookUpFar, player.lockLookUpNear, n) * kRadiansPerDegree;
    return framing;
}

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

bool LineForward(Vec3 body, Vec3 targetPoint, Vec3& outForward) {
    const float x = targetPoint.x - body.x;
    const float z = targetPoint.z - body.z;
    const float length = std::hypot(x, z);
    if (length <= kMinimumAimDistance)
        return false;
    outForward = {x / length, 0.0f, z / length};
    return true;
}

// 画面でプレイヤーが立つ側。ロックを始める時は肩越しのずらしと同じ側。横への入力が lockSideSwitchSeconds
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

// 移動の入力の前。ロック中はプレイヤーから対象への向き（カメラを線から外しても、前で対象へまっすぐ進み、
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
        float weight = 1.0f - SmoothstepBetween(kMoveBasisTurnStartDegrees * kRadiansPerDegree,
                                                kMoveBasisTurnEndDegrees * kRadiansPerDegree, std::abs(gap));
        if (!active)
            weight *= player.lockAmount;
        yaw += gap * weight;
    }
    player.moveForward = {std::sin(yaw), 0.0f, std::cos(yaw)};
}

// ボスの突っ込み：対象の見る点の動きから、プレイヤーへ近づく水平の速さを出し（ボスの AI は読まない）、
// lockRushSpeedMin を超えた分に応じて、カメラを下げて上げる。近づきが止まったら lockRushReleaseSeconds で戻す。
// 対象が跳んだ（一瞬で離れた所へ現れた・切り替えた）フレームは速さに入れない。active はロックの構図を使っている間。
// framing に足す。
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
                player.lockRushSpeed =
                    VectorMath::Approach(player.lockRushSpeed, approach, kRushSpeedSmoothSeconds, dt);
            }
        }
        player.lockRushPoint = targetPoint;
        player.lockRushPointKnown = true;
        const float span = std::max(kRushSpanMinimum, player.lockRushSpeedFull - player.lockRushSpeedMin);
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
    shot.tanHalfWidth = std::max(kMinimumTanHalfWidth, std::tan(fov * 0.5f) * aspect);
    return shot;
}

// ロックオン中：対象の向きへ回る。回る速さに上限を付け、対象が背後へ現れても振り回さない。対象が高い所にいる時（ボスの
// 跳躍）は、その分だけ見上げる。shot がある時（ロックオン。演出の向く点を追う時と騎乗中は nullptr で普段の追い方）は、
// 近いほど追うならしを長く・回る速さの上限を低くし、見下ろしを近さで混ぜ、現れた・切り替えた後はゆっくり向き直す。
// さらに二人の構図：線から外した向きへ回り、対象が画面の遊びの中にある間は回らない。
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
            1.0f - SmoothstepBetween(player.lockTurnNearDistance, player.lockTurnFarDistance, flatDistance);
        yawSeconds = Lerp(player.lockYawSeconds, player.lockYawSecondsNear, closeness);
        yawMaxSpeed = Lerp(player.lockYawMaxSpeed, player.lockYawMaxSpeedNear, closeness);
        basePitch = Lerp(player.lockPitchFar, player.lockPitchNear, player.lockNearness);
        minPitch = std::max(minPitch, player.lockMinPitch);
        if (player.lockReacquiring)
            StepReacquire(player, aimYaw, flatDistance, yawSeconds, yawMaxSpeed);
    }
    float pitchFollow = player.lockPitchFollow;
    bool holdYaw = false;
    if (shot != nullptr && player.giantLock.active) {
        // 大きい相手：距離の段で決めた見下ろし・見上げの限度・回る速さ。真上を通る・縁の下に隠れた間は向きを変えない。
        const PlayerGiantLock& giant = player.giantLock;
        yawSeconds = giant.yawSeconds;
        yawMaxSpeed = giant.yawMaxSpeed;
        basePitch = giant.pitch;
        minPitch = giant.minPitch;
        pitchFollow = giant.pitchFollow;
        holdYaw = giant.holdYaw;
    }
    if (holdYaw)
        player.cameraYawVelocity = 0.0f;
    else if (flatDistance > kMinimumAimDistance)
        player.cameraYaw = SmoothDampAngle(player.cameraYaw, aimYaw, player.cameraYawVelocity, yawSeconds,
                                           yawMaxSpeed * kRadiansPerDegree, dt);
    const float elevation = std::atan2(targetPoint.y - pivot.y, flatDistance + player.cameraDistance);
    const float wantedPitch =
        std::clamp(basePitch * kRadiansPerDegree - elevation * pitchFollow,
                   std::min(minPitch, limits.maxPitch) * kRadiansPerDegree, limits.maxPitch * kRadiansPerDegree);
    player.cameraPitchNow = SmoothDamp(player.cameraPitchNow, wantedPitch, player.cameraPitchVelocity,
                                       player.lockPitchSeconds, kNoSpeedLimit, dt);
}

// ロックの印：見る点に印の絵（lockMarkerImage。無ければ縁取り付きの小さいひし形）を出す。不透明度は
// lockMarkerOpacity から 1 までをゆっくり行き来する。画面の大きさ・縦横比は直前に描けた画面の
// 写し（TryGetViewSnapshot）から、姿勢と画角はこのフレームに出した値を使う（写しの姿勢は 1 フレーム遅れるので、
// 回っている間に印が対象からずれないように）。写しが無い時は 1920×1080 とみなす。
// 出した印の位置（1920×1080 の画面の画素）は player.lockMarkerX・Y（出していない時は負。確かめの記録用）。
void DrawLockMarker(HIKARI::WorldView& world, Player& player, const HIKARI::GameProjectCameraPose& pose, bool show,
                    Vec3 point, float dt) {
    constexpr uint64_t kMarkerEdgeId = 0x5444325010ull;
    constexpr uint64_t kMarkerId = 0x5444325011ull;
    constexpr int kMarkerOrder = 50;
    using UiLayout::kReferenceHeight;
    using UiLayout::kReferenceWidth;
    constexpr float kEdgePixels = 3.0f;
    // 縁取りの色と、印の不透明度に対する濃さ。
    const Vec3 kEdgeColor{0.05f, 0.04f, 0.04f};
    constexpr float kEdgeOpacityShare = 0.6f;
    player.lockMarkerX = player.lockMarkerY = -1.0f;
    if (!show || player.lockMarkerOpacity <= 0.0f || player.lockMarkerSize <= 0.0f) {
        player.lockMarkerClock = 0.0f;
        return;
    }
    player.lockMarkerClock += dt;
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
    const auto diamond = [&](uint64_t id, int order, float size, Vec3 color, float opacity) {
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
        world.GetUi().SubmitSprite(UiLayout::kSolidTexture, request);
    };
    // 出始め（時計 0）は不透明度の値から、ゆっくり 1 まで上がって戻る。
    const float breath =
        0.5f - 0.5f * std::cos(player.lockMarkerClock * player.lockMarkerBreathRate * 2.0f * VectorMath::kPi);
    const float opacity = player.lockMarkerOpacity + (1.0f - player.lockMarkerOpacity) * breath;
    if (player.lockMarkerImage.IsSet()) {
        const float side = player.lockMarkerImageSize;
        HIKARI::Ui::ImageStyle style{};
        style.tint = {1.0f, 1.0f, 1.0f, opacity};
        (void)HIKARI::Ui::Image(player.lockMarkerImage, x - side * 0.5f, y - side * 0.5f, side, side, style);
        return;
    }
    const float size = player.lockMarkerSize;
    diamond(kMarkerEdgeId, kMarkerOrder, size + kEdgePixels, kEdgeColor, opacity * kEdgeOpacityShare);
    const HIKARI::Color color = player.lockMarkerColor;
    diamond(kMarkerId, kMarkerOrder + 1, size, {color.r, color.g, color.b}, opacity);
}

} // namespace Project_TD2_2::PlayerCameraDetail
