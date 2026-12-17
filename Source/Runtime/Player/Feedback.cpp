#include "Feedback.h"

#include <algorithm>
#include <cmath>

#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Project/CameraLensTypes.h"
#include "FeedbackCamera.h"
#include "../Common/VectorMath.h"

namespace Project_TD2_2 {
namespace Feedback {

namespace {

float RemainingShare(float elapsed, float duration) { return 1.0f - elapsed / duration; }

} // namespace
namespace {

using VectorMath::kRadiansPerDegree;
using VectorMath::kTau;

} // namespace

uint64_t RequestHitStop(HIKARI::WorldView& world, uint64_t sourceId, int priority, int frames, float scale) {
    if (frames <= 0 || scale >= 1.0f)
        return 0;
    HIKARI::GameProjectTimeDilationRequest request{};
    request.sourceId = sourceId;
    request.priority = priority;
    request.scale = std::max(0.0f, scale);
    request.durationUnscaledSeconds = static_cast<float>(frames) / kFramesPerSecond;
    return world.GetTimeDilation().Request(request);
}

bool Rumble(HIKARI::WorldView& world, float low, float high, int frames) {
    if (frames <= 0 || (low <= 0.0f && high <= 0.0f))
        return false;
    return world.GetInput().SetGamepadVibration(low, high, static_cast<float>(frames) / kFramesPerSecond);
}

void StartCameraShake(CameraShake& shake, const CameraShakeParams& params) {
    shake.active = false;
    if (params.frames <= 0 || (params.amplitude <= 0.0f && params.kickDistance <= 0.0f && params.fovDegrees == 0.0f))
        return;
    shake.params = params;
    shake.ageSeconds = 0.0f;
    shake.durationSeconds = static_cast<float>(params.frames) / kFramesPerSecond;
    shake.active = true;
}

void SustainCameraShake(CameraShake& shake, float period, float amplitude, float frequency, float minimumFalloff) {
    shake.ageSeconds = std::fmod(shake.ageSeconds, period);
    const float envelope = RemainingShare(shake.ageSeconds, shake.durationSeconds);
    shake.params.amplitude = amplitude / std::max(envelope * envelope, minimumFalloff);
    shake.params.frequency = frequency;
}

bool SubmitCameraShake(HIKARI::WorldView& world, CameraShake& shake, HIKARI::Entity preferredCamera, float unscaledDt,
                       HIKARI::GameProjectFloat3* offsetOut) {
    if (!shake.active)
        return false;
    const auto& params = shake.params;
    const float envelope = std::clamp(RemainingShare(shake.ageSeconds, shake.durationSeconds), 0.0f, 1.0f);
    const float falloff = envelope * envelope;
    const float phase = kTau * params.frequency * shake.ageSeconds;
    const float strength = params.amplitude * falloff;
    const float kick = params.kickDistance * falloff;
    HIKARI::GameProjectCameraModifier modifier{};
    modifier.sourceId = params.sourceId;
    modifier.priority = params.priority;
    // 視点と注視点を一緒にずらし、傾きで酔わせない。
    modifier.localPositionOffset = {std::cos(phase) * strength, std::sin(phase) * strength, 0.0f};
    modifier.localTargetOffset = modifier.localPositionOffset;
    modifier.worldPositionOffset = {params.kickDirection.x * kick, params.kickDirection.y * kick,
                                    params.kickDirection.z * kick};
    modifier.worldTargetOffset = modifier.worldPositionOffset;
    modifier.verticalFovOffsetRadians = params.fovDegrees * kRadiansPerDegree * falloff;
    modifier.cameraObjectHandle = FeedbackCamera::Resolve(world, preferredCamera);
    if (offsetOut != nullptr)
        *offsetOut = modifier.localPositionOffset;
    // 停止中も実時間で戻し、停止そのものが揺れを延ばさないようにする。
    shake.ageSeconds += std::max(0.0f, unscaledDt);
    if (shake.ageSeconds >= shake.durationSeconds)
        shake.active = false;
    return modifier.cameraObjectHandle != 0 && world.GetCamera().SubmitModifier(modifier);
}

namespace {

// 一撃の弱まり：収まる秒の終わりで、山の 2% ほどまで下がる。
constexpr float kPunchDecay = 4.0f;
// 首の振れを注視点のずれにする時の、目から注視点までの長さの下限 (m)。
constexpr float kMinimumAimMeters = 0.5f;
// 震えの上下・左右・傾きで、周期をそろえない比と、傾きの割合。
constexpr float kRattlePitchRate = 1.31f;
constexpr float kRattleRollRate = 0.77f;
constexpr float kRattleRollShare = 0.6f;
// 振動の要求を 1 フレームごとに出し直す時の長さ（秒。フレームが遅れても途切れない）。
constexpr float kRumbleHoldSeconds = 0.05f;

// 一撃のいまの割合（山で 1。行き過ぎると負）。
float PunchEnvelope(const CameraPunch& punch) {
    const float t = punch.ageSeconds / std::max(punch.params.seconds, 1.0e-3f);
    return std::exp(-kPunchDecay * t) *
           std::cos(kTau * std::max(punch.params.springFrequency, 0.0f) * punch.ageSeconds);
}

// 一撃のいまの強さの目安（強い方を残すための比べ）。
float PunchStrength(const CameraPunchParams& params) {
    return VectorMath::Length(params.push) * 4.0f + std::fabs(params.pitchDegrees) + std::fabs(params.yawDegrees) +
           std::fabs(params.rollDegrees) + std::fabs(params.fovDegrees) * 0.5f + params.rattleDegrees;
}

// 首の振れ（度）を、注視点のずれ（カメラの局所。m）にする。
HIKARI::GameProjectFloat3 AimOffset(HIKARI::WorldView& world, float pitchDegrees, float yawDegrees) {
    HIKARI::GameProjectCameraPose pose{};
    float reach = kMinimumAimMeters;
    if (world.GetCamera().GetRenderedPose(pose))
        reach = std::max(reach, VectorMath::Length(VectorMath::Difference(pose.target, pose.eye)));
    return {std::tan(yawDegrees * kRadiansPerDegree) * reach, std::tan(pitchDegrees * kRadiansPerDegree) * reach, 0.0f};
}

bool SubmitRoll(HIKARI::WorldView& world, uint64_t sourceId, int priority, uint64_t camera, float degrees) {
    HIKARI::GameProjectCameraRollModifier roll{};
    roll.cameraObjectHandle = camera;
    roll.sourceId = sourceId;
    roll.priority = priority;
    roll.localRollRadians = degrees * kRadiansPerDegree;
    return world.GetCamera().SubmitRollModifier(roll);
}

// 振動の段取りの、いまの低い・高いの強さ。
void RumbleLevels(const RumblePulse& pulse, float& low, float& high) {
    low = 0.0f;
    high = 0.0f;
    if (!pulse.active)
        return;
    const float frame = pulse.ageSeconds * kFramesPerSecond;
    const float hit = static_cast<float>(std::max(pulse.params.hitFrames, 0));
    if (frame < hit) {
        low = pulse.params.low;
        high = pulse.params.high;
        return;
    }
    const float left = 1.0f - (frame - hit) / static_cast<float>(std::max(pulse.params.tailFrames, 1));
    low = pulse.params.tailLow * std::max(left, 0.0f);
    high = pulse.params.tailHigh * std::max(left, 0.0f);
}

} // namespace

void StartCameraPunch(CameraPunch& punch, const CameraPunchParams& params) {
    if (!(params.seconds > 0.0f))
        return;
    if (punch.active && PunchStrength(punch.params) *
                                std::exp(-kPunchDecay * punch.ageSeconds / std::max(punch.params.seconds, 1.0e-3f)) >
                            PunchStrength(params))
        return;
    punch.params = params;
    punch.ageSeconds = 0.0f;
    punch.active = true;
}

bool SubmitCameraPunch(HIKARI::WorldView& world, CameraPunch& punch, HIKARI::Entity preferredCamera, float unscaledDt) {
    if (!punch.active)
        return false;
    const CameraPunchParams& params = punch.params;
    const float envelope = PunchEnvelope(punch);
    const float left = std::exp(-kPunchDecay * punch.ageSeconds / std::max(params.seconds, 1.0e-3f));
    const float phase = kTau * params.rattleFrequency * punch.ageSeconds;
    const float rattle = params.rattleDegrees * left;
    const float pitch = params.pitchDegrees * envelope + rattle * std::sin(phase * kRattlePitchRate + 0.7f);
    const float yaw = params.yawDegrees * envelope + rattle * std::sin(phase);
    const float roll =
        params.rollDegrees * envelope + rattle * kRattleRollShare * std::sin(phase * kRattleRollRate + 1.9f);
    HIKARI::GameProjectCameraModifier modifier{};
    modifier.sourceId = params.sourceId;
    modifier.priority = params.priority;
    modifier.worldPositionOffset = VectorMath::Scale(params.push, envelope);
    modifier.worldTargetOffset = modifier.worldPositionOffset;
    modifier.localTargetOffset = AimOffset(world, pitch, yaw);
    modifier.verticalFovOffsetRadians = params.fovDegrees * kRadiansPerDegree * envelope;
    modifier.cameraObjectHandle = FeedbackCamera::Resolve(world, preferredCamera);
    punch.ageSeconds += std::max(0.0f, unscaledDt);
    if (punch.ageSeconds >= params.seconds)
        punch.active = false;
    if (modifier.cameraObjectHandle == 0)
        return false;
    (void)SubmitRoll(world, params.sourceId ^ 1u, params.priority, modifier.cameraObjectHandle, roll);
    return world.GetCamera().SubmitModifier(modifier);
}

bool SubmitCameraTremor(HIKARI::WorldView& world, uint64_t sourceId, int priority, HIKARI::Entity preferredCamera,
                        float degrees, float frequency, float& clock, float unscaledDt) {
    clock += std::max(0.0f, unscaledDt);
    if (!(degrees > 0.0f)) {
        clock = std::fmod(clock, 60.0f);
        return false;
    }
    const float phase = kTau * std::max(frequency, 0.0f) * clock;
    HIKARI::GameProjectCameraModifier modifier{};
    modifier.sourceId = sourceId;
    modifier.priority = priority;
    modifier.localTargetOffset =
        AimOffset(world, degrees * std::sin(phase * kRattlePitchRate), degrees * std::sin(phase + 1.3f));
    modifier.cameraObjectHandle = FeedbackCamera::Resolve(world, preferredCamera);
    if (modifier.cameraObjectHandle == 0)
        return false;
    (void)SubmitRoll(world, sourceId ^ 1u, priority, modifier.cameraObjectHandle,
                     degrees * kRattleRollShare * std::sin(phase * kRattleRollRate + 0.4f));
    return world.GetCamera().SubmitModifier(modifier);
}

void StartRumblePulse(RumblePulse& pulse, const RumblePulseParams& params) {
    if (params.hitFrames <= 0 && params.tailFrames <= 0)
        return;
    float low = 0.0f;
    float high = 0.0f;
    RumbleLevels(pulse, low, high);
    if (low + high > params.low + params.high)
        return;
    pulse.params = params;
    pulse.ageSeconds = 0.0f;
    pulse.active = true;
}

bool SubmitRumble(HIKARI::WorldView& world, RumblePulse& pulse, float steadyLow, float steadyHigh, float unscaledDt) {
    float low = 0.0f;
    float high = 0.0f;
    RumbleLevels(pulse, low, high);
    if (pulse.active) {
        pulse.ageSeconds += std::max(0.0f, unscaledDt);
        if (pulse.ageSeconds * kFramesPerSecond >=
            static_cast<float>(std::max(pulse.params.hitFrames, 0) + std::max(pulse.params.tailFrames, 0)))
            pulse.active = false;
    }
    low = std::clamp(std::max(low, steadyLow), 0.0f, 1.0f);
    high = std::clamp(std::max(high, steadyHigh), 0.0f, 1.0f);
    if (low <= 0.0f && high <= 0.0f)
        return false;
    return world.GetInput().SetGamepadVibration(low, high, kRumbleHoldSeconds);
}

bool SubmitMotionBlur(HIKARI::WorldView& world, uint64_t sourceId, int priority, float weight, float shutterDegrees,
                      float maxPixels, uint64_t cameraHandle) {
    HIKARI::GameProjectCameraMotionBlurRequest blur{};
    blur.cameraObjectHandle = cameraHandle;
    blur.sourceId = sourceId;
    blur.priority = priority;
    blur.weight = weight;
    blur.settings.enabled = 1;
    blur.settings.shutterAngleDegrees = std::clamp(shutterDegrees, 0.0f, 360.0f);
    blur.settings.maxBlur1080pPixels = std::clamp(maxPixels, 0.0f, 64.0f);
    return world.GetCamera().SubmitMotionBlur(blur);
}

// 一瞬のぼかしの、いまの強さ（0〜1。出した瞬間が 1、二乗に弱まる）。
static float BlurPulseWeight(const BlurPulse& pulse) {
    if (!pulse.active || !(pulse.durationSeconds > 0.0f))
        return 0.0f;
    const float envelope = std::clamp(RemainingShare(pulse.ageSeconds, pulse.durationSeconds), 0.0f, 1.0f);
    return envelope * envelope;
}

void StartBlurPulse(BlurPulse& pulse, const BlurPulseParams& params) {
    if (params.frames <= 0 || !(params.shutterDegrees > 0.0f) || !(params.maxPixels > 0.0f))
        return;
    if (pulse.params.shutterDegrees * BlurPulseWeight(pulse) > params.shutterDegrees)
        return;
    pulse.params = params;
    pulse.ageSeconds = 0.0f;
    pulse.durationSeconds = static_cast<float>(params.frames) / kFramesPerSecond;
    pulse.active = true;
}

bool SubmitBlur(HIKARI::WorldView& world, uint64_t sourceId, int priority, BlurPulse& pulse, float restShutterDegrees,
                float restPixels, float unscaledDt) {
    const float weight = BlurPulseWeight(pulse);
    // 停止中も実時間で戻す。
    if (pulse.active) {
        pulse.ageSeconds += std::max(0.0f, unscaledDt);
        if (pulse.ageSeconds >= pulse.durationSeconds)
            pulse.active = false;
    }
    const bool rest = restShutterDegrees > 0.0f && restPixels > 0.0f;
    const float restShutter = rest ? restShutterDegrees : 0.0f;
    const float restLength = rest ? restPixels : 0.0f;
    const float shutter = std::max(restShutter, restShutter + (pulse.params.shutterDegrees - restShutter) * weight);
    const float length = std::max(restLength, restLength + (pulse.params.maxPixels - restLength) * weight);
    if (!(shutter > 0.0f) || !(length > 0.0f))
        return false;
    return SubmitMotionBlur(world, sourceId, priority, 1.0f, shutter, length);
}

bool SubmitCameraOffset(HIKARI::WorldView& world, uint64_t sourceId, int priority,
                        HIKARI::GameProjectFloat3 localOffset) {
    HIKARI::GameProjectCameraModifier modifier{};
    modifier.sourceId = sourceId;
    modifier.priority = priority;
    modifier.localPositionOffset = localOffset;
    modifier.localTargetOffset = localOffset;
    modifier.cameraObjectHandle = FeedbackCamera::Resolve(world);
    return modifier.cameraObjectHandle != 0 && world.GetCamera().SubmitModifier(modifier);
}

} // namespace Feedback
} // namespace Project_TD2_2
