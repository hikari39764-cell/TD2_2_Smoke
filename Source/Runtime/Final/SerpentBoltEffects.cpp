#include <algorithm>
#include <cmath>

#include <string_view>

#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Project/CameraViewSnapshot.h"
#include "../Common/ComponentLookup.h"
#include "../Common/FixedTick.h"
#include "../Common/VectorMath.h"
#include "../Common/VfxPlayback.h"
#include "../Common/GameSound.h"
#include "../Player/Feedback.h"
#include "../Player/Player.h"
#include "../Mount/CloudMountSpeedFx.h"
#include "../Player/PlayerRules.h"
#include "SerpentBodyShape.h"

namespace Project_TD2_2 {
namespace {

using VectorMath::Add;
using VectorMath::Clamp01;
using VectorMath::Difference;
using VectorMath::Dot;
using VectorMath::Length;
using VectorMath::Scale;
using Vec3 = HIKARI::GameProjectFloat3;

// カメラの揺れの出し元の番号と優先度（筋斗雲の揺れより上。演出のカメラには掛からない）。
constexpr uint64_t kShakeSource = 0x5444325301ull;
constexpr int kShakePriority = 320;
constexpr uint64_t kFeelShakeSource = 0x5444325302ull;
// 吠えた時の全画面の効果（FlightSpeed）の出し元の番号と優先度、立ち上がる秒、強いまま続く割合（出ている秒に対して）、
// 流れの中心にする所（頭の位置から前へ m）。
constexpr uint64_t kRoarBlurSource = 0x5444325304ull;
constexpr int kRoarBlurPriority = 6;
constexpr float kRoarBlurRise = 0.06f;
constexpr float kRoarBlurHold = 0.35f;
constexpr float kRoarFaceMeters = 8.0f;

// 線分 a–b の上の、point にいちばん近い点。
Vec3 NearestOnSegment(Vec3 a, Vec3 b, Vec3 point) {
    const Vec3 ab = Difference(b, a);
    const float length2 = Dot(ab, ab);
    return length2 > 0.0f ? Add(a, Scale(ab, Clamp01(Dot(Difference(point, a), ab) / length2))) : a;
}

} // namespace

void SerpentBoltEffects::Fire(HIKARI::WorldView& world, const SerpentBolt& bolt, SerpentLook& look, float gain,
                              bool arena) {
    // 島の上の戦いの落雷は、プレイヤーのすぐそばへ続けて落ちるので、光の弱いエフェクトを使う（あれば）。
    const HIKARI::VfxAsset& strikeEffect =
        arena && look.arenaBoltStrikeEffect.IsSet() ? look.arenaBoltStrikeEffect : look.boltStrikeEffect;
    SerpentLookState& state = look.state;
    if (bolt.phase != SerpentBoltPhase::Strike || bolt.serial == 0u || bolt.quiet)
        return;
    for (const uint32_t fired : state.boltFired)
        if (fired == bolt.serial)
            return;
    state.boltFired[state.boltFiredNext] = bolt.serial;
    state.boltFiredNext = (state.boltFiredNext + 1u) % state.boltFired.size();
    // 道を横切る長い線（追跡戦）は、両端が遠いので、線の上のプレイヤーにいちばん近い所を「落ちた所」として扱う。
    Vec3 struck = bolt.target;
    if (bolt.line) {
        ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView object, Player&) {
            HIKARI::GameProjectTransform transform{};
            if (object.GetWorldTransform(transform))
                struck = NearestOnSegment(bolt.origin, bolt.target, transform.position);
        });
        gain *= look.boltLineShakeScale;
    } else if (strikeEffect.IsSet()) {
        // 落ちた所の閃光・光・火花と、出る所（体の上）の小さい閃光。道を横切る長い線（追跡戦）には、落ちる所が無いので
        // 出さない（プレイヤーのそばで光らせると、灯りが筋斗雲と空気を照らして、画面ぜんたいが白く飛ぶ）。
        if (look.boltStrikeScale > 0.0f)
            VfxPlayback::PlayOneShot(world, strikeEffect, struck, look.boltStrikeScale * gain);
        if (look.boltOriginScale > 0.0f)
            VfxPlayback::PlayOneShot(world, strikeEffect, bolt.origin, look.boltOriginScale * gain);
    }
    GameSound::PlayAt(Se::BossThunder, {struck.x, struck.y, struck.z});
    // カメラの揺れ：プレイヤーに近いほど強い。
    if (look.boltShake <= 0.0f || look.boltShakeRange <= 0.0f)
        return;
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView object, Player&) {
        HIKARI::GameProjectTransform transform{};
        if (!object.GetWorldTransform(transform))
            return;
        const float near = 1.0f - Clamp01(Length(Difference(struck, transform.position)) / look.boltShakeRange);
        const float amplitude = look.boltShake * near * near * gain;
        if (amplitude <= 0.005f || (state.boltShake.active && state.boltShake.params.amplitude > amplitude))
            return;
        Feedback::CameraShakeParams params{};
        params.sourceId = kShakeSource;
        params.priority = kShakePriority;
        params.frames = std::max(1, look.boltShakeFrames);
        params.amplitude = amplitude;
        params.frequency = look.boltShakeFrequency;
        params.fovDegrees = look.boltShakeFov * near;
        Feedback::StartCameraShake(state.boltShake, params);
    });
}

void SerpentBoltEffects::Step(HIKARI::WorldView& world, const SerpentState* serpent, SerpentLook& look, float dt) {
    if (serpent != nullptr && look.lookEnabled && serpent->mode != SerpentMode::Hidden)
        for (const SerpentBolt& bolt : serpent->bolts)
            Fire(world, bolt, look, 1.0f, serpent->mode == SerpentMode::Arena);
    // 入りの演出で吠えた時・拍 Final.Bolt の雷。
    for (size_t index = 0; index < look.state.showStrikeCount; ++index)
        Fire(world, look.state.showStrikes[index], look, look.state.showStrikeGains[index]);
    // 島の上の戦いの手応え：規則が番号を進めたら、強さの 2 乗で揺らす。
    SerpentLookState& state = look.state;
    // 頭が地面に刺さった：刺さった所に、土くれと砂の輪を 1 度出す（煙の頭の重さを、地面の側で見せる）。
    if (serpent != nullptr && serpent->slamSerial != state.slamDebrisSerial) {
        state.slamDebrisSerial = serpent->slamSerial;
        if (look.lookEnabled && look.slamDebrisEffect.IsSet())
            VfxPlayback::PlayOneShot(world, look.slamDebrisEffect, serpent->slamAt,
                                     std::max(look.slamDebrisScale * serpent->slamScale, 0.1f));
    }
    // 島に巻き付く演出で、体が叩きつけられた・地を滑った：大きな土煙。
    if (serpent != nullptr && serpent->coilDustSerial != state.coilDustSerial) {
        state.coilDustSerial = serpent->coilDustSerial;
        if (look.lookEnabled && look.coilDustEffect.IsSet())
            VfxPlayback::PlayOneShot(world, look.coilDustEffect, serpent->coilDustAt,
                                     std::max(look.coilDustScale * serpent->coilDustScale, 0.1f));
    }
    // 頭を叩きつけた衝撃：衝撃の輪（画面のゆがみ）を 1 度出す（爆発は出さない。伏せた頭が隠れる）。
    if (serpent != nullptr && serpent->blastSerial != state.biteBlastSerial) {
        state.biteBlastSerial = serpent->blastSerial;
        if (look.lookEnabled && look.biteShockEffect.IsSet())
            VfxPlayback::PlayOneShot(world, look.biteShockEffect, serpent->blastAt, std::max(look.biteShockScale, 0.1f));
    }
    // 落雷の前触れ：落ちる所の地面が明滅する。
    if (serpent != nullptr && serpent->warnSerial != state.warnSerial) {
        state.warnSerial = serpent->warnSerial;
        GameSound::PlayAt(Se::BossElectricCharge, {serpent->warnAt.x, serpent->warnAt.y, serpent->warnAt.z});
        if (look.lookEnabled && look.boltWarnEffect.IsSet())
            VfxPlayback::PlayOneShot(world, look.boltWarnEffect, serpent->warnAt, std::max(look.boltWarnScale, 0.1f));
    }
    // 吠えた時と、突きの間（飛びかかり・突進）：頭から外へ画面が流れる（速度感の全画面の効果を、頭を流れの中心にして
    // 出す。島の上の戦いだけ）。吠えた時は筋を薄くして声の圧に、突きの間は筋を出して速さに見せる。
    if (serpent != nullptr && look.lookEnabled && serpent->mode == SerpentMode::Arena && look.roarBlurProfile.IsSet()) {
        float roar = 0.0f;
        if (serpent->roarSeconds >= 0.0f && look.roarBlurStrength > 0.0f) {
            const float total = std::max(look.roarBlurSeconds, 0.1f);
            const float t = serpent->roarSeconds;
            if (t < total) {
                const float fall =
                    VectorMath::Smoothstep((t - total * kRoarBlurHold) / (total * (1.0f - kRoarBlurHold)));
                roar = Clamp01(look.roarBlurStrength * Clamp01(t / kRoarBlurRise) * (1.0f - fall));
            }
        }
        const float rush = Clamp01(look.rushBlurStrength * Clamp01(serpent->rush));
        if (roar > 0.005f || rush > 0.005f) {
            const bool rushing = rush > roar;
            float u = 0.5f;
            float v = 0.5f;
            float radius = 0.0f;
            HIKARI::GameProjectCameraViewSnapshot snapshot{};
            CloudMountSpeedFxView view{};
            if (CloudMountSpeedFx::ReadView(world, snapshot, view)) {
                const Vec3 face = Add(serpent->headPosition,
                                      Scale(VectorMath::Normalize(serpent->headForward, Vec3{0.0f, 0.0f, 1.0f}),
                                            kRoarFaceMeters));
                if (!CloudMountSpeedFx::SphereOnScreen(view, face, 1.0f, u, v, radius)) {
                    u = 0.5f;
                    v = 0.5f;
                }
            }
            HIKARI::GameProjectActionPostFrameRequest request{};
            request.sourceId = kRoarBlurSource;
            request.priority = kRoarBlurPriority;
            request.values[0] = {std::max(roar, rush), std::clamp(u, -0.5f, 1.5f), std::clamp(v, -0.5f, 1.5f), 0.0f};
            request.channelMasks[0] = 1u | 2u | 4u;
            // 体を守る楕円は使わない。
            request.values[1] = {0.5f, 0.5f, 0.0f, 0.0f};
            request.channelMasks[1] = 1u | 2u | 4u | 8u;
            request.values[2] = {rushing ? look.rushBlurSharpRadius : look.roarBlurSharpRadius,
                                 rushing ? look.rushBlurFullRadius : look.roarBlurFullRadius,
                                 rushing ? look.rushBlurLength : look.roarBlurLength, 0.0f};
            request.channelMasks[2] = 1u | 2u | 4u;
            request.values[3] = {rushing ? look.rushBlurStreaks : look.roarBlurStreaks, 0.0f, 0.0f, 0.0f};
            request.channelMasks[3] = 1u;
            (void)world.GetPresentationVfx().SubmitActionPostProfile(std::string_view(look.roarBlurProfile.guid), request);
        }
    }
    if (serpent != nullptr && serpent->impactSerial != state.feelSerial) {
        state.feelSerial = serpent->impactSerial;
        const float trauma = Clamp01(serpent->impactTrauma);
        const float power = trauma * trauma;
        Feedback::CameraShakeParams params{};
        params.sourceId = kFeelShakeSource;
        params.priority = kShakePriority;
        params.frames = std::max(1, static_cast<int>(std::lround(look.feelShakeFrames * (0.5f + 0.5f * trauma))));
        params.amplitude = look.feelShake * power;
        params.frequency = look.feelShakeFrequency;
        params.fovDegrees = look.feelShakeFov * power;
        if (!state.feelShake.active || state.feelShake.params.amplitude <= params.amplitude)
            Feedback::StartCameraShake(state.feelShake, params);
        // コントローラーの振動（強い手応えほど、強く長く）。
        const float rumble = Clamp01(look.feelRumble) * power;
        if (rumble > 0.0f) {
            const int frames =
                std::max(1, static_cast<int>(std::lround(look.feelRumbleFrames * (0.5f + 0.5f * trauma))));
            Feedback::StartRumblePulse(state.rumble, {rumble, rumble * 0.7f, frames, rumble * 0.4f, 0.0f, frames / 2});
        }
    }
    if (!state.boltShake.active && !state.feelShake.active)
        return;
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView, Player& player) {
        if (state.boltShake.active)
            Feedback::SubmitCameraShake(world, state.boltShake, PlayerRules::GetCamera(player), std::max(dt, 0.0f));
        if (state.feelShake.active)
            Feedback::SubmitCameraShake(world, state.feelShake, PlayerRules::GetCamera(player), std::max(dt, 0.0f));
    });
}

} // namespace Project_TD2_2
