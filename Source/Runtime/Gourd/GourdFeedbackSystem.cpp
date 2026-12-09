#include "GourdFeedbackSystem.h"

#include <algorithm>
#include <cmath>
#include <string_view>

#include "HIKARI/Project/ActionViews.h"
#include "../Common/ComponentLookup.h"
#include "../Common/FixedTick.h"
#include "../Common/GameLog.h"
#include "../Common/GameSession.h"
#include "../Common/GameSound.h"
#include "../Common/VectorMath.h"
#include "../Player/Feedback.h"
#include "../Player/FeedbackCamera.h"
#include "GourdCatchFeedback.h"
#include "GourdComponent.h"
#include "GourdRules.h"
#include "GourdAwakenFx.h"
#include "GourdScreenFx.h"
#include "GourdShotComponent.h"
#include "GourdShotVisuals.h"

namespace Project_TD2_2 {
namespace {

using ComponentLookup::ForEachOnObject;

using VectorMath::kRadiansPerDegree;
using VectorMath::kTau;
constexpr uint64_t kCameraSource = 0x5444324701ull;
constexpr int kCameraPriority = 310;
// 発射時の色ずれを識別する番号と優先度。
constexpr uint64_t kChromaSource = 0x5444324702ull;
constexpr int kChromaPriority = 310;
// 目覚めた砲撃の発射の瞬間の、放射状のぼかし（速度感の全画面の効果を、筋なしで短く出す）：識別する番号と優先度、
// はっきり見える真ん中の半径・ぼかし切る半径・ぼかしの長さ（画面の高さを 1 として）。
constexpr uint64_t kBlurSource = 0x5444324703ull;
constexpr int kBlurPriority = 7;
constexpr float kBlurSharpRadius = 0.16f;
constexpr float kBlurFullRadius = 0.75f;
constexpr float kBlurLength = 0.08f;

void LogStart(const GourdShot& shot) {
    if (shot.traceEveryFrames <= 0)
        return;
    const auto& feedback = shot.feedback;
    GameLog::InfoBounded<256>(
        "GourdFeedback", "Start tick=%llu shot=%llu frames=%d kick=%.6f shake=%.6f active=%d fire=%d cameraScale=%.3f",
        static_cast<unsigned long long>(shot.processedTick), static_cast<unsigned long long>(shot.shotsFired),
        feedback.cameraFrames, static_cast<double>(feedback.cameraKickDistance * feedback.cameraScale),
        static_cast<double>(feedback.cameraShakeAmplitude), static_cast<int>(feedback.active),
        static_cast<int>(shot.lastShotFire), static_cast<double>(feedback.cameraScale));
}

bool SubmitCamera(HIKARI::WorldView& world, HIKARI::ObjectView object, const GourdFeedback& feedback,
                  HIKARI::GameProjectCameraModifier& modifier) {
    const float duration = FixedTick::Seconds(feedback.cameraFrames);
    const float envelope = VectorMath::Clamp01(1.0f - feedback.ageSeconds / duration);
    const float strength = envelope * envelope;
    const float phase = kTau * feedback.cameraShakeFrequency * feedback.ageSeconds;
    const float shake = feedback.cameraShakeAmplitude * strength;
    // 火弾は後退幅と視野角だけを強める（cameraScale）。揺れ幅は変えない。
    const float kick = feedback.cameraKickDistance * feedback.cameraScale * strength;
    modifier.sourceId = kCameraSource ^ object.GetHandle().value;
    modifier.priority = kCameraPriority;
    modifier.worldPositionOffset = {-feedback.direction.x * kick, -feedback.direction.y * kick,
                                    -feedback.direction.z * kick};
    modifier.worldTargetOffset = modifier.worldPositionOffset;
    modifier.localPositionOffset = {std::sin(phase) * shake, std::cos(phase) * shake, 0.0f};
    modifier.localTargetOffset = modifier.localPositionOffset;
    modifier.verticalFovOffsetRadians = feedback.cameraFovDegrees * feedback.cameraScale * kRadiansPerDegree * strength;
    HIKARI::Entity camera{};
    ForEachOnObject<Gourd>(object, [&](HIKARI::ObjectView, Gourd& gourd) { camera = gourd.camera; });
    modifier.cameraObjectHandle = FeedbackCamera::Resolve(world, camera);
    if (modifier.cameraObjectHandle == 0)
        return false;
    return world.GetCamera().SubmitModifier(modifier);
}

// 火弾の状態が始まった瞬間に、ヒョウタンの口から短く炎を噴く合図を 1 回だけ出す（残りを延ばしただけの時は出さない）。
// 合図は砲撃の一度きりのエフェクトの枠（砲口の枠）で出すので、流体域の数は増えない。
void StepFireStart(HIKARI::ObjectView object, GourdShot& shot) {
    bool fire = false;
    HIKARI::GameProjectFloat3 mouth{}, aim{0.0f, 0.0f, 1.0f};
    ForEachOnObject<Gourd>(object, [&](HIKARI::ObjectView, Gourd& gourd) {
        fire = GourdRules::IsFireShot(gourd);
        // 合図は見えている口から（描画のヒョウタン）。
        mouth = gourd.drawMouthPosition;
        aim = gourd.drawAimDirection;
    });
    const bool started = fire && !shot.feedback.observedFireShot;
    shot.feedback.observedFireShot = fire;
    if (!started)
        return;
    GameSound::Play(Se::GourdFireIgnite);
    GourdShotVisuals::QueueBurst(shot, GourdBurstKind::FireStart, true, mouth, aim, 1.0f);
    if (shot.traceEveryFrames > 0) {
        GameLog::InfoBounded<192>("GourdFeedback", "FireShotStart tick=%llu mouth=(%.3f,%.3f,%.3f) effect=%d",
                                  static_cast<unsigned long long>(shot.processedTick), static_cast<double>(mouth.x),
                                  static_cast<double>(mouth.y), static_cast<double>(mouth.z),
                                  static_cast<int>(shot.fireStartEffect.IsSet() && shot.fireStartScale > 0.0f));
    }
}

void StepFeedback(HIKARI::WorldView& world, HIKARI::ObjectView object, GourdShot& shot,
                  const HIKARI::FrameContext& frame) {
    auto& feedback = shot.feedback;
    if (feedback.observedDryFires != shot.dryFires) {
        feedback.observedDryFires = shot.dryFires;
        GameSound::Play(Se::GourdDryFire);
        Feedback::Rumble(world, 0.0f, feedback.dryFireRumble, feedback.dryFireRumbleFrames);
    }
    if (feedback.observedShots != shot.shotsFired) {
        feedback.observedShots = shot.shotsFired;
        GameSound::Play(Se::GourdFire);
        feedback.ageSeconds = 0.0f;
        feedback.direction = shot.muzzleDirection;
        // 手応えの値を項目から写す。押し続けの連射の 2 発目からは弱める。
        const float chain = shot.chainShots > 1 ? std::clamp(shot.feelChainScale, 0.0f, 1.0f) : 1.0f;
        feedback.cameraFrames = std::max(1, shot.feelCameraFrames);
        feedback.cameraKickDistance = std::max(0.0f, shot.feelKickDistance) * chain;
        feedback.cameraFovDegrees = std::max(0.0f, shot.feelFovDegrees) * chain;
        feedback.cameraShakeAmplitude = std::max(0.0f, shot.feelShakeAmplitude) * chain;
        feedback.chromaPixels = std::max(0.0f, shot.feelChromaPixels) * chain;
        feedback.active = feedback.cameraKickDistance > 0.0f || feedback.cameraShakeAmplitude > 0.0f ||
                          feedback.cameraFovDegrees > 0.0f;
        // 火弾の発射は、カメラ・色ずれ・振動を倍率の分だけ強める。
        const bool fire = shot.lastShotFire;
        feedback.cameraScale = fire ? std::max(0.0f, feedback.fireCameraScale) : 1.0f;
        feedback.chromaScale = fire ? std::max(0.0f, feedback.fireChromaScale) : 1.0f;
        float rumbleScale = fire ? std::max(0.0f, feedback.fireRumbleScale) : 1.0f;
        // 目覚めた砲撃の発射は、さらに強く・長く（揺れ幅も強める）。
        if (shot.lastShotAwakened) {
            feedback.cameraFrames = std::max(feedback.cameraFrames, shot.awakenFeelFrames);
            feedback.cameraScale = std::max(feedback.cameraScale, shot.awakenFeelScale);
            feedback.chromaScale = std::max(feedback.chromaScale, shot.awakenChromaScale);
            feedback.cameraShakeAmplitude *= std::max(0.0f, shot.awakenShakeScale);
            rumbleScale = std::max(rumbleScale, 2.0f);
            // 火を吸った後の目覚めた砲撃は、さらに強く。
            if (fire) {
                const float more = std::max(shot.awakenFireFeelScale, 1.0f);
                feedback.cameraScale *= more;
                feedback.cameraShakeAmplitude *= more;
            }
        }
        Feedback::Rumble(world, std::min(1.0f, feedback.rumbleLow * rumbleScale),
                         std::min(1.0f, feedback.rumbleHigh * rumbleScale), feedback.rumbleFrames);
        LogStart(shot);
    }
    const float duration = FixedTick::Seconds(feedback.cameraFrames);
    if (!feedback.active || duration <= 0.0f || feedback.ageSeconds >= duration) {
        feedback.active = false;
        return;
    }
    // 目覚めた砲撃の発射の瞬間：画面の真ん中から外へ、短い放射状のぼかし（砲の圧。すぐ消える）。
    // 目覚めの全画面の効果（awakenFxProfile）がある時は、そちらが流れを出す（全画面の効果は 1 つしか掛からない）。
    if (shot.lastShotAwakened && !shot.awakenFxProfile.IsSet() && shot.awakenBlurProfile.IsSet() &&
        shot.awakenBlurStrength > 0.0f) {
        const float seconds = std::max(shot.awakenBlurSeconds, 0.02f);
        if (feedback.ageSeconds < seconds) {
            const float fade = 1.0f - feedback.ageSeconds / seconds;
            HIKARI::GameProjectActionPostFrameRequest blur{};
            blur.sourceId = kBlurSource ^ object.GetHandle().value;
            blur.priority = kBlurPriority;
            blur.values[0] = {VectorMath::Clamp01(shot.awakenBlurStrength) * fade * fade, 0.5f, 0.5f, 0.0f};
            blur.channelMasks[0] = 1u | 2u | 4u;
            blur.values[1] = {0.5f, 0.5f, 0.0f, 0.0f};
            blur.channelMasks[1] = 1u | 2u | 4u | 8u;
            blur.values[2] = {kBlurSharpRadius, kBlurFullRadius, kBlurLength, 0.0f};
            blur.channelMasks[2] = 1u | 2u | 4u;
            blur.values[3] = {0.0f, 0.0f, 0.0f, 0.0f};
            blur.channelMasks[3] = 1u;
            (void)world.GetPresentationVfx().SubmitActionPostProfile(std::string_view(shot.awakenBlurProfile.guid), blur);
        }
    }
    HIKARI::GameProjectCameraModifier modifier{};
    const bool accepted = SubmitCamera(world, object, feedback, modifier);
    // 発射の瞬間だけ、画面の色をずらして砲の圧を伝える。毎フレーム出し直す種類の効果で、時間が過ぎれば自然に消える。
    const float chromaSeconds = FixedTick::Seconds(feedback.chromaFrames);
    if (chromaSeconds > 0.0f && feedback.ageSeconds < chromaSeconds && feedback.chromaPixels > 0.0f) {
        const float fade = 1.0f - feedback.ageSeconds / chromaSeconds;
        HIKARI::GameProjectActionCinematicGradeRequest grade{};
        grade.sourceId = kChromaSource ^ object.GetHandle().value;
        grade.priority = kChromaPriority;
        grade.weight = fade;
        grade.chromaticSeparationPixels = feedback.chromaPixels * feedback.chromaScale * fade;
        grade.contrastStrength = feedback.chromaContrast * feedback.chromaScale * fade;
        world.GetPresentationVfx().SubmitActionCinematicGrade(grade);
    }
    if (shot.traceEveryFrames > 0) {
        GameLog::InfoBounded<384>(
            "GourdFeedback",
            "Camera tick=%llu age=%.6f accepted=%d camera=%llu world=(%.6f,%.6f,%.6f) "
            "local=(%.6f,%.6f,%.6f)",
            static_cast<unsigned long long>(shot.processedTick), static_cast<double>(feedback.ageSeconds),
            static_cast<int>(accepted), static_cast<unsigned long long>(modifier.cameraObjectHandle),
            static_cast<double>(modifier.worldPositionOffset.x), static_cast<double>(modifier.worldPositionOffset.y),
            static_cast<double>(modifier.worldPositionOffset.z), static_cast<double>(modifier.localPositionOffset.x),
            static_cast<double>(modifier.localPositionOffset.y), static_cast<double>(modifier.localPositionOffset.z));
    }
    // 停止中も実時間で戻し、停止を再び延長しない。
    feedback.ageSeconds += std::max(0.0f, frame.unscaledDt);
}

} // namespace

void GourdFeedbackSystem::LateUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!GameSession::IsPlaying(frame))
        return;
    ComponentLookup::ForEachGame<GourdShot>([&](HIKARI::ObjectView object, GourdShot& shot) {
        StepFireStart(object, shot);
        StepFeedback(world, object, shot, frame);
    });
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView object, Gourd& gourd) {
        GourdCatchFeedback::Update(world, object, gourd, frame);
        GourdScreenFx::Update(world, object, gourd, frame);
        // 目覚めたひょうたんの全画面の効果（吸い込みの効果より後に送る。強い方が掛かる）。
        ComponentLookup::ForEachOnObject<GourdShot>(
            object, [&](HIKARI::ObjectView, GourdShot& shot) { GourdAwakenFx::Update(world, object, gourd, shot, frame); });
    });
}

} // namespace Project_TD2_2
