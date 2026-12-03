#include "GourdAbsorbVisuals.h"

#include <algorithm>
#include <cmath>

#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Project/VfxView.h"
#include "../Common/FixedTick.h"
#include "../Common/VectorMath.h"
#include "../Common/VfxParameters.h"
#include "../Common/VfxPlayback.h"
#include "../Player/FeedbackCamera.h"
#include "GourdRules.h"

namespace Project_TD2_2 {
namespace {

using VectorMath::kRadiansPerDegree;
using VectorMath::kTau;
// 縦の震えを横と違う周期にして、同じ円を描き続けないようにする。
constexpr float kShakeVerticalRatio = 1.37f;
constexpr uint64_t kCameraSource = 0x5444324801ull;
// 発射の反動を、吸い込みの寄りより優先させる。
constexpr int kCameraPriority = 305;
// 吸い込み中の振動は毎フレーム延長する。入力が切れた後に残る長さ。
constexpr float kRumbleRefreshSeconds = 0.1f;
// 引き込みの寄り：規則の進み（tick ごと）へ寄せる速さ（1/秒）。入り切ったら、すぐ戻す。
constexpr float kPullRiseRate = 14.0f;
constexpr float kPullFallRate = 9.0f;
// 飲み込んだ直後の膨らみを、ひと弾みして収める。
constexpr float kGulpBounceDecay = 4.0f;
constexpr float kGulpBounceCycles = 1.25f;

void UpdateEffect(HIKARI::WorldView& world, HIKARI::ObjectView object, Gourd& gourd, bool absorbing,
                  const HIKARI::FrameContext& frame) {
    // 口の域は使う間だけ出す。同時に描ける流体の域には上限があり、弾と爆発の枠を空けておく。
    gourd.mouthIdleSeconds = absorbing ? 0.0f : gourd.mouthIdleSeconds + std::max(0.0f, frame.gameDt);
    const bool retired = gourd.mouthIdleSeconds >= FixedTick::Seconds(gourd.absorbRetireFrames);
    if (!gourd.enabled || !gourd.poseInitialized || !gourd.absorbEffect.IsSet() || gourd.absorbEffectScale <= 0.0f ||
        (!absorbing && (retired || !gourd.absorbVfx.IsValid()))) {
        GourdAbsorbVisuals::Stop(world, gourd);
        return;
    }
    const auto vfx = world.GetVfx();
    HIKARI::GameProjectTransform transform{};
    transform.position = gourd.drawMouthPosition;
    // 吸い込み中の口は霧の集まる点を向いているので、口の向きがそのまま流れの軸（資産の +X）になる。
    transform.rotation = VectorMath::RotationFromXAxis(gourd.drawAimDirection);
    transform.scale = {gourd.absorbEffectScale, gourd.absorbEffectScale, gourd.absorbEffectScale};
    HIKARI::GameProjectVfxParameterOverrides parameters{};
    // 口の演出は、実際に吸えている速さで強める。霧の無い所では弱く、満杯で吸えない間は absorbFullEffect まで弱める。
    // 「入らない」の噴きの間だけは、口の域の霧の筋を blockedPuffEffect まで濃くし、その霧を
    // GourdAbsorbField::SubmitPushBack の力が口の向く先へ押し戻す（噴きの残りに比例して戻す）。
    const bool blocked = GourdRules::IsBlocked(gourd);
    const float intake = VectorMath::Clamp01(gourd.intakeRate / std::max(0.1f, gourd.absorbFullIntake));
    const float level = gourd.absorbIdleEffect + (1.0f - gourd.absorbIdleEffect) * intake;
    const float puff = gourd.blockedPuffEffect * static_cast<float>(gourd.blockedPuffLeft) /
                       static_cast<float>(std::max(1, gourd.blockedPuffFrames));
    const float blockedLevel = std::max(gourd.absorbFullEffect, puff);
    VfxParameters::SetFloat(parameters, "input.on", !absorbing ? 0.0f : blocked ? blockedLevel : level);
    if (gourd.absorbVfx.IsValid() && !vfx.IsActive(gourd.absorbVfx))
        gourd.absorbVfx = {};
    if (!gourd.absorbVfx.IsValid()) {
        HIKARI::GameProjectVfxPlayRequest play{};
        play.asset = VfxPlayback::Reference(gourd.absorbEffect);
        play.ownerObjectHandle = object.GetHandle().value;
        play.transform = transform;
        play.loopMode = HIKARI::GameProjectVfxLoopMode::Loop;
        play.parameters = parameters;
        gourd.absorbVfx = vfx.Play(play);
        return;
    }
    HIKARI::GameProjectVfxUpdateRequest update{};
    update.updateTransform = 1;
    update.updateParameters = 1;
    update.transform = transform;
    update.parameters = parameters;
    vfx.Update(gourd.absorbVfx, update);
}

void UpdateCamera(HIKARI::WorldView& world, HIKARI::ObjectView object, Gourd& gourd, bool absorbing,
                  const HIKARI::FrameContext& frame) {
    const float step = std::max(0.0f, frame.unscaledDt) * FixedTick::kPerSecond /
                       static_cast<float>(std::max(1, gourd.absorbFovEaseFrames));
    gourd.absorbBlend = VectorMath::Clamp01(gourd.absorbBlend + (absorbing ? step : -step));
    // 引き込みの寄り：捕まえた斬撃が口へ入るまで、さらに寄せて、震えを強める（吸い込みをやめていても）。
    const float pullTarget = VectorMath::Clamp01(gourd.pullProgress);
    const float pullStep =
        std::max(0.0f, frame.unscaledDt) * (pullTarget > gourd.pullBlend ? kPullRiseRate : kPullFallRate);
    gourd.pullBlend = pullTarget > gourd.pullBlend ? std::min(pullTarget, gourd.pullBlend + pullStep)
                                                   : std::max(pullTarget, gourd.pullBlend - pullStep);
    const float pull = gourd.pullBlend * gourd.pullBlend;
    const bool moving = gourd.absorbBlend > 0.0f || pull > 0.0f;
    gourd.absorbSeconds = moving ? gourd.absorbSeconds + std::max(0.0f, frame.unscaledDt) : 0.0f;
    if (!moving)
        return;
    HIKARI::GameProjectCameraModifier modifier{};
    modifier.cameraObjectHandle = FeedbackCamera::Resolve(world, gourd.camera);
    if (modifier.cameraObjectHandle == 0)
        return;
    modifier.sourceId = kCameraSource ^ object.GetHandle().value;
    modifier.priority = kCameraPriority;
    // 寄りと戻りの両端をなめらかにして、視野角の切り替わりを感じさせない。
    const float eased = VectorMath::Smoothstep(gourd.absorbBlend);
    modifier.verticalFovOffsetRadians =
        -(gourd.absorbFovDegrees * eased + gourd.pullFovDegrees * pull) * kRadiansPerDegree;
    // 引き込まれる力を、細かい震えで伝える。視点と注視点を一緒にずらし、画面を傾けない。
    const float phase = kTau * gourd.absorbShakeFrequency * gourd.absorbSeconds;
    const float shake = gourd.absorbShakeAmplitude * eased + gourd.pullShakeAmplitude * pull;
    modifier.localPositionOffset = {std::sin(phase) * shake, std::sin(phase * kShakeVerticalRatio) * shake, 0.0f};
    modifier.localTargetOffset = modifier.localPositionOffset;
    world.GetCamera().SubmitModifier(modifier);
}

void UpdateRumble(HIKARI::WorldView& world, Gourd& gourd, bool absorbing) {
    const bool full = GourdRules::IsFull(gourd);
    // 満杯で吸えない「入らない」になった（吸い込みを始めた時か、吸っている間に満杯になった時）。
    const bool blockedNow = gourd.blockedObserved != gourd.blockedCount;
    gourd.blockedObserved = gourd.blockedCount;
    if (((absorbing && full && !gourd.wasFull) || blockedNow) && gourd.fullRumbleFrames > 0 &&
        gourd.fullRumble > 0.0f) {
        // 満杯の合図。これ以降は振動を止め、吸っても増えないことを手で分からせる。
        world.GetInput().SetGamepadVibration(gourd.fullRumble, gourd.fullRumble,
                                             FixedTick::Seconds(gourd.fullRumbleFrames));
    } else if (gourd.pullBlend > 0.0f && gourd.pullRumble > 0.0f) {
        // 引き込みの間：口へ近づくほど強く（入り切った瞬間の重い振動へつなぐ）。
        world.GetInput().SetGamepadVibration(gourd.pullRumble * gourd.pullBlend,
                                             0.5f * gourd.pullRumble * gourd.pullBlend, kRumbleRefreshSeconds);
    } else if (absorbing && !full && !GourdRules::IsBlocked(gourd) && gourd.absorbRumble > 0.0f) {
        world.GetInput().SetGamepadVibration(gourd.absorbRumble, 0.0f, kRumbleRefreshSeconds);
    }
    gourd.wasFull = full;
}

} // namespace

void GourdAbsorbVisuals::Update(HIKARI::WorldView& world, HIKARI::ObjectView object, Gourd& gourd,
                                const HIKARI::FrameContext& frame) {
    const bool absorbing = gourd.enabled && gourd.absorbing && gourd.poseInitialized;
    // 捕まえた斬撃を飲み込んでいる間は、吸い込みをやめていても口のエフェクトを保つ（カメラの寄りと振動は保たない）。
    const bool mouthOpen = absorbing || (gourd.enabled && gourd.poseInitialized && GourdRules::IsSwallowing(gourd));
    UpdateEffect(world, object, gourd, mouthOpen, frame);
    UpdateCamera(world, object, gourd, absorbing && !GourdRules::IsBlocked(gourd), frame);
    UpdateRumble(world, gourd, absorbing);
}

float GourdAbsorbVisuals::ScalePulse(Gourd& gourd, float dt) {
    // 刃を呑み込んだ膨らみは、ヒットストップ中も見えるようゲーム時間で戻す。
    if (gourd.catchPulseObserved != gourd.catchCount) {
        gourd.catchPulseObserved = gourd.catchCount;
        gourd.catchPulseLeft = gourd.catchPulseSeconds;
    }
    gourd.catchPulseLeft = std::max(0.0f, gourd.catchPulseLeft - dt);
    const float gulp = gourd.catchPulseSeconds > 0.0f ? gourd.catchPulseLeft / gourd.catchPulseSeconds : 0.0f;
    // 膨らんで、弾んで戻る：始めが最大。catchPulseBounce の割合だけ、戻りながら逆へ縮んでから落ち着く。
    const float bounce = VectorMath::Clamp01(gourd.catchPulseBounce);
    const float swell = (1.0f - bounce) * gulp * gulp + bounce * std::exp(-kGulpBounceDecay * (1.0f - gulp)) *
                                                            std::cos(kGulpBounceCycles * kTau * (1.0f - gulp)) * gulp;
    // 吸い込み中は脈を打つように膨らむ（見た目だけ。口の位置と吸い込みの規則は変えない）。
    return (1.0f + gourd.absorbPulseScale * gourd.absorbBlend *
                       (0.5f + 0.5f * std::sin(kTau * gourd.absorbPulseFrequency * gourd.absorbSeconds))) *
           (1.0f + gourd.catchPulseScale * (gourd.catchSmall ? gourd.catchSmallScale : 1.0f) * swell);
}

void GourdAbsorbVisuals::Stop(HIKARI::WorldView& world, Gourd& gourd) {
    if (!gourd.absorbVfx.IsValid())
        return;
    const auto vfx = world.GetVfx();
    if (vfx.IsActive(gourd.absorbVfx))
        vfx.Stop(gourd.absorbVfx);
    gourd.absorbVfx = {};
}

} // namespace Project_TD2_2
