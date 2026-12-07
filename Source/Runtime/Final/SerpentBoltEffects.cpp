#include <algorithm>
#include <cmath>

#include "../Common/ComponentLookup.h"
#include "../Common/FixedTick.h"
#include "../Common/VectorMath.h"
#include "../Common/VfxPlayback.h"
#include "../Player/Feedback.h"
#include "../Player/Player.h"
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

// 線分 a–b の上の、point にいちばん近い点。
Vec3 NearestOnSegment(Vec3 a, Vec3 b, Vec3 point) {
    const Vec3 ab = Difference(b, a);
    const float length2 = Dot(ab, ab);
    return length2 > 0.0f ? Add(a, Scale(ab, Clamp01(Dot(Difference(point, a), ab) / length2))) : a;
}

} // namespace

void SerpentBoltEffects::Fire(HIKARI::WorldView& world, const SerpentBolt& bolt, SerpentLook& look, float gain) {
    SerpentLookState& state = look.state;
    if (bolt.phase != SerpentBoltPhase::Strike || bolt.serial == 0u)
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
    } else if (look.boltStrikeEffect.IsSet()) {
        // 落ちた所の閃光・光・火花と、出る所（体の上）の小さい閃光。道を横切る長い線（追跡戦）には、落ちる所が無いので
        // 出さない（プレイヤーのそばで光らせると、灯りが筋斗雲と空気を照らして、画面ぜんたいが白く飛ぶ）。
        if (look.boltStrikeScale > 0.0f)
            VfxPlayback::PlayOneShot(world, look.boltStrikeEffect, struck, look.boltStrikeScale * gain);
        if (look.boltOriginScale > 0.0f)
            VfxPlayback::PlayOneShot(world, look.boltStrikeEffect, bolt.origin, look.boltOriginScale * gain);
    }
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
            Fire(world, bolt, look, 1.0f);
    // 入りの演出で吠えた時・拍 Final.Bolt の雷。
    for (size_t index = 0; index < look.state.showStrikeCount; ++index)
        Fire(world, look.state.showStrikes[index], look, look.state.showStrikeGains[index]);
    if (!look.state.boltShake.active)
        return;
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView, Player& player) {
        Feedback::SubmitCameraShake(world, look.state.boltShake, PlayerRules::GetCamera(player), std::max(dt, 0.0f));
    });
}

} // namespace Project_TD2_2
