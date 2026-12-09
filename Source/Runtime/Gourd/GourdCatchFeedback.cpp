#include "GourdCatchFeedback.h"

#include <algorithm>
#include <cmath>

#include "../Common/ComponentLookup.h"
#include "../Common/FixedTick.h"
#include "../Common/GameLog.h"
#include "../Common/VectorMath.h"
#include "../Common/VfxParameters.h"
#include "../Common/VfxPlayback.h"
#include "../Common/GameSound.h"
#include "../Player/PlayerRules.h"

namespace Project_TD2_2::GourdCatchFeedback {
namespace {

constexpr uint64_t kCatchHitStopSource = 0x5444324703ull;
constexpr uint64_t kCatchCameraSource = 0x5444324704ull;
constexpr uint64_t kBiteHitStopSource = 0x5444324705ull;
constexpr uint64_t kBiteCameraSource = 0x5444324706ull;
// 吸い取りのエフェクトの色の入力。
constexpr const char* kTintInput = "input.color";

// 続けて捕まえた刃で止めが重なると吸い込みが間延びする。
uint64_t RequestCatchStop(HIKARI::WorldView& world, float& cooldown, uint64_t source, int frames, float timeScale,
                          int cooldownFrames) {
    if (!(cooldown <= 0.0f))
        return 0;
    const uint64_t token = Feedback::RequestHitStop(world, source, Feedback::kCatchPriority, frames, timeScale);
    cooldown = FixedTick::Seconds(std::max(0, cooldownFrames));
    return token;
}

// 項目の色に明るさを掛けて、エフェクトの入力の色へ。
HIKARI::GameProjectFloat3 Tint(const HIKARI::Color& color, float glow) {
    return {color.r * glow, color.g * glow, color.b * glow};
}

// 一度きりのエフェクトを、変換と色の入力（input.color）を付けて出す。受け付けられたら true。
bool PlayTinted(HIKARI::WorldView& world, const HIKARI::VfxAsset& asset, const HIKARI::GameProjectTransform& transform,
                HIKARI::GameProjectFloat3 color) {
    HIKARI::GameProjectVfxPlayRequest play{};
    play.asset = VfxPlayback::Reference(asset);
    play.transform = transform;
    play.loopMode = HIKARI::GameProjectVfxLoopMode::OneShot;
    VfxParameters::SetColor(play.parameters, kTintInput, color);
    return world.GetVfx().Play(play).IsValid();
}

// 噛む：ボスの斬撃・ナイフが吸い込みに捕まった瞬間。短い止めと鋭い振動を 1 つ、口から捕まえた所へ走る
// 火花の線。続けて捕まった分（X 字の 2 本・ナイフの扇）は、止めを重ねない。
void StepBite(HIKARI::WorldView& world, HIKARI::ObjectView object, Gourd& gourd, const HIKARI::FrameContext& frame) {
    gourd.biteStopCooldown = std::max(0.0f, gourd.biteStopCooldown - std::max(0.0f, frame.unscaledDt));
    if (gourd.biteObserved == gourd.biteCount) {
        Feedback::SubmitCameraShake(world, gourd.biteShake, gourd.camera, frame.unscaledDt);
        return;
    }
    gourd.biteObserved = gourd.biteCount;
    const uint64_t token =
        RequestCatchStop(world, gourd.biteStopCooldown, kBiteHitStopSource ^ object.GetHandle().value,
                         gourd.biteHitStopFrames, gourd.biteHitStopScale, gourd.catchHitStopCooldownFrames);
    const bool rumble = Feedback::Rumble(world, gourd.biteRumbleLow, gourd.biteRumbleHigh, gourd.biteRumbleFrames);
    // カメラの打ち込み：一瞬だけ寄って、小さく揺れる。
    Feedback::CameraShakeParams punch{};
    punch.sourceId = kBiteCameraSource ^ object.GetHandle().value;
    punch.priority = Feedback::kCatchPriority;
    punch.frames = gourd.biteCameraFrames;
    punch.fovDegrees = gourd.biteFovDegrees;
    punch.amplitude = gourd.biteShakeAmplitude;
    Feedback::StartCameraShake(gourd.biteShake, punch);
    Feedback::SubmitCameraShake(world, gourd.biteShake, gourd.camera, frame.unscaledDt);
    // 資産の発生範囲を伸ばし、口から刃を捕まえた点まで火花を走らせる。
    bool effectPlayed = false;
    const HIKARI::GameProjectFloat3 mouth = gourd.drawMouthPosition;
    const HIKARI::GameProjectFloat3 to{gourd.bitePosition.x - mouth.x, gourd.bitePosition.y - mouth.y,
                                       gourd.bitePosition.z - mouth.z};
    const float distance = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z);
    if (gourd.biteEffect.IsSet() && distance > 0.05f) {
        HIKARI::GameProjectTransform transform{};
        transform.position = mouth;
        transform.rotation = VectorMath::RotationFromXAxis({to.x / distance, to.y / distance, to.z / distance});
        transform.scale = {distance, 1.0f, 1.0f};
        effectPlayed =
            PlayTinted(world, gourd.biteEffect, transform,
                       Tint(gourd.biteFire ? gourd.catchFireColor : gourd.catchMistColor, gourd.catchEffectGlow));
    }
    GameLog::InfoBounded<192>(
        "GourdFeedback", "Bite tick=%llu count=%llu stopToken=%llu rumble=%d effect=%d fire=%d distance=%.2f",
        static_cast<unsigned long long>(gourd.processedTick), static_cast<unsigned long long>(gourd.biteCount),
        static_cast<unsigned long long>(token), static_cast<int>(rumble), static_cast<int>(effectPlayed),
        static_cast<int>(gourd.biteFire), static_cast<double>(distance));
}

// 呑み込む：ボスの斬撃・ナイフが口へ入り切った瞬間の手応え。止め・重い振動・カメラの押しと揺れと視野角・口のエフェクト
// （ヒョウタンの膨らみは GourdAbsorbVisuals）。
void StepCatch(HIKARI::WorldView& world, HIKARI::ObjectView object, Gourd& gourd, const HIKARI::FrameContext& frame) {
    gourd.catchStopCooldown = std::max(0.0f, gourd.catchStopCooldown - std::max(0.0f, frame.unscaledDt));
    if (gourd.catchObservedCount == gourd.catchCount) {
        Feedback::SubmitCameraShake(world, gourd.catchShake, gourd.camera, frame.unscaledDt);
        return;
    }
    gourd.catchObservedCount = gourd.catchCount;
    GameSound::Play(Se::GourdAbsorb);
    const uint64_t owner = object.GetHandle().value;
    // 続けて入る間（X 字の 2 本・ナイフの扇）は、止めを重ねない。ほかの手応えは 1 つごとに出す。
    const uint64_t token =
        RequestCatchStop(world, gourd.catchStopCooldown, kCatchHitStopSource ^ owner, gourd.catchHitStopFrames,
                         gourd.catchHitStopScale, gourd.catchHitStopCooldownFrames);
    const bool rumble = Feedback::Rumble(world, gourd.catchRumbleLow, gourd.catchRumbleHigh, gourd.catchRumbleFrames);
    Feedback::CameraShakeParams shake{};
    shake.sourceId = kCatchCameraSource ^ owner;
    shake.priority = Feedback::kCatchPriority;
    shake.frames = gourd.catchFovFrames;
    shake.fovDegrees = gourd.catchFovDegrees;
    // 呑み込んだ反動：口の向きと逆へ押されて戻り、小さく揺れる。
    shake.amplitude = gourd.catchShakeAmplitude;
    shake.kickDistance = gourd.catchKickDistance;
    shake.kickDirection = {-gourd.drawAimDirection.x, -gourd.drawAimDirection.y, -gourd.drawAimDirection.z};
    Feedback::StartCameraShake(gourd.catchShake, shake);
    const bool fovAccepted = Feedback::SubmitCameraShake(world, gourd.catchShake, gourd.camera, frame.unscaledDt);
    // 動きのぼかしの一瞬：押しと揺れが、画の流れになって見える。
    // （ぼかしは、プレイヤーのカメラが、戦いの間のふだんの分に重ねて出す。）
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView, Player& player) {
        PlayerRules::KickBlur(player, gourd.catchBlurShutter, gourd.catchBlurPixels, gourd.catchBlurFrames);
    });
    // 合図のエフェクトは口の位置で一度だけ。空なら何も出さない。
    bool effectPlayed = false;
    if (gourd.catchEffect.IsSet()) {
        HIKARI::GameProjectTransform transform{};
        transform.position = gourd.drawMouthPosition;
        const float size = gourd.catchSmall ? gourd.catchSmallScale : 1.0f;
        transform.scale = {size, size, size};
        effectPlayed =
            PlayTinted(world, gourd.catchEffect, transform,
                       Tint(gourd.catchFire ? gourd.catchFireColor : gourd.catchMistColor, gourd.catchEffectGlow));
    }
    GameLog::InfoBounded<192>(
        "GourdFeedback",
        "Catch tick=%llu count=%llu stopFrames=%d stopToken=%llu rumble=%d fovActive=%d fovAccepted=%d "
        "effect=%d fire=%d",
        static_cast<unsigned long long>(gourd.processedTick), static_cast<unsigned long long>(gourd.catchCount),
        gourd.catchHitStopFrames, static_cast<unsigned long long>(token), static_cast<int>(rumble),
        static_cast<int>(gourd.catchShake.active), static_cast<int>(fovAccepted), static_cast<int>(effectPlayed),
        static_cast<int>(gourd.catchFire));
}

} // namespace

void Update(HIKARI::WorldView& world, HIKARI::ObjectView object, Gourd& gourd, const HIKARI::FrameContext& frame) {
    StepBite(world, object, gourd, frame);
    StepCatch(world, object, gourd, frame);
}

} // namespace Project_TD2_2::GourdCatchFeedback
