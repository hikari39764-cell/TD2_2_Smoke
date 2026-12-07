#include "PlayerCameraInternal.h"

#include <algorithm>
#include <cmath>

#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Extend/World.h"

// 自由視点（ロックしていない間）のカメラ：視点の入力、背中側へ戻す、見下ろしを戻す、ボスが近い時の引き。
namespace Project_TD2_2::PlayerCameraDetail {
namespace {

using VectorMath::kRadiansPerDegree;
using VectorMath::kTau;
using VectorMath::Lerp;

// 視点の入力として数えるスティックの倒し量（遊びの中の小さなずれで、自動の動きが止まり続けないように）。
constexpr float kLookStickThreshold = 0.1f;
// 移動の入力として数える倒し量（背中側へ戻す）。
constexpr float kRecenterInputThreshold = 0.1f;
// 背中側へ戻す速さを、目標の速さへ寄せるならし（秒。臨界減衰のばねで、速さの変わり方も跳ばない）。
// 急に回り出す・急に止まると酔うので、出だしと止まり際をならす。視点の入力が来た時だけは、ならさずにすぐ止める
// （マウスに逆らって回らない）。
constexpr float kRecenterRateSeconds = 0.25f;
// 後ろへ走る判定の境で戻す速さが跳ばないように、境の手前のこの角（度）の間で、なめらかに 0 へ落とす。
constexpr float kRecenterBackFadeDegrees = 20.0f;

// 背中側へ戻す：移動の入力があり、視点の入力が freeRecenterDelay 無い間、向きを進む向きへ回す。
// 目標の速さは差の角 ÷ freeRecenterSeconds（freeRecenterMaxSpeed まで）で、いまの速さを kRecenterRateSeconds でそこへ
// 寄せる（出だし・止まり際をならす）。後ろへ走る間（差が freeRecenterBackAngle より大きい）は目標を 0 にし、
// ボスが近い間は freeRecenterNearBossFade の分だけ弱める。進む向きを行き過ぎない。
void StepRecenter(Player& player, float dt) {
    if (!player.freeRecenterEnabled) {
        player.freeRecenterRate = 0.0f;
        player.freeRecenterRateVelocity = 0.0f;
        return;
    }
    const float push = std::min(1.0f, std::hypot(player.moveInput.x, player.moveInput.z));
    // 回避の間は戻さない（横へ転がるとカメラが回り、どこへ転がったかが分かりにくくなる）。回っていた速さは
    // ならして止める。
    const bool rolling = player.freeRecenterHoldInRoll && player.state == PlayerState::Roll;
    float gap = 0.0f;
    float wanted = 0.0f;
    if (!rolling && push > kRecenterInputThreshold && player.cameraLookIdleSeconds >= player.freeRecenterDelay) {
        gap = std::remainder(std::atan2(player.moveInput.x, player.moveInput.z) - player.cameraYaw, kTau);
        const float back = player.freeRecenterBackAngle * kRadiansPerDegree;
        const float weight =
            1.0f - SmoothstepBetween(back - kRecenterBackFadeDegrees * kRadiansPerDegree, back, std::abs(gap));
        const float maxSpeed = player.freeRecenterMaxSpeed * kRadiansPerDegree;
        // ならしが 0 以下（シーンに直接書いた値）なら、上限の速さで回す。
        const float speed =
            player.freeRecenterSeconds > 0.0f ? gap / player.freeRecenterSeconds : std::copysign(maxSpeed, gap);
        // ボスが近い間は弱める（ロックせずにボスの周りを横へ動く時、カメラがボスを画面の外へ回さないように）。
        // 近さの量は前のフレームの値（StepBossAware はこの後に進める。ならしてあるので 1 フレームの遅れは見えない）。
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

// 見下ろしを戻す：視点の入力が freePitchReturnDelay 無かったら、見下ろしを cameraPitch へならして戻す。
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

} // namespace

// 視点の入力をそのまま角度に足す（ならさない。マウスに遅れると酔う）。
// 見上げ・見下ろしが限度の外にある間（騎乗の要求が終わって限度が狭まった直後）は、一度に戻さず releaseSeconds で
// 限度へ寄せる。入力で外へ広げることはしない。限度の内では今までどおり。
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

// 背中側へ戻す・見下ろしを戻すを、ならさずにすぐ止める（視点の入力が来た・ロックの押しで戻し始めた・自由視点でない）。
void StopFreeAuto(Player& player) {
    player.freeRecenterRate = 0.0f;
    player.freeRecenterRateVelocity = 0.0f;
    player.freePitchReturnVelocity = 0.0f;
}

// 自由視点の自動の動き。FreeLook の後に呼ぶ。looked はこのフレームに視点の入力があったか、resetRequested は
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
        const float t = SmoothstepBetween(0.0f, player.freeLockResetSeconds, player.cameraResetElapsed);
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

// ボスが近い：ボス（lockTarget）との水平の距離から近さの量（0〜1）を決め、freeBossAwareSeconds でならす。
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
        wanted = 1.0f - SmoothstepBetween(player.freeBossAwareFullDistance, player.freeBossAwareDistance, flatDistance);
    }
    player.freeBossAware = SmoothDamp(player.freeBossAware, wanted, player.freeBossAwareVelocity,
                                      player.freeBossAwareSeconds, kNoSpeedLimit, dt);
}

} // namespace Project_TD2_2::PlayerCameraDetail
