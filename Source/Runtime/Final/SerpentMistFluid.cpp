#include "SerpentMistFluid.h"

#include <algorithm>
#include <cmath>

#include "../Common/ComponentLookup.h"
#include "../Common/FluidChannels.h"
#include "../Common/FluidSubmit.h"
#include "../Common/VectorMath.h"
#include "../Common/VfxPlayback.h"
#include "../Player/Player.h"

namespace Project_TD2_2 {
namespace {

using namespace VectorMath;

// 送り物の番号：塊ごとに、煙・芯・弾けた時の押し。
constexpr uint64_t kSmokeBase = 300u;
constexpr uint64_t kCoreBase = 320u;
constexpr uint64_t kBurstBase = 340u;
// 域：これより離れたら、追わずに置き直す (m)。進む速さをならす秒と、狙いへ寄せる秒。
constexpr float kSnapMeters = 30.0f;
constexpr float kVelocitySeconds = 0.25f;
constexpr float kFollowSeconds = 0.3f;
// 塊がいなくなってから、残った煙が消えるまで域を残す秒。
constexpr float kLingerSeconds = 2.5f;
// 注入の球が 1 点を通り過ぎる間の、重み（中心から (1 − r/R)²）の平均と、強さを決める時の速さの下限 (m/秒)。
constexpr float kFalloffMean = 1.0f / 3.0f;
constexpr float kMinPassSpeed = 8.0f;
// 注入の強さの上限（エンジンの上限は 10000）。
constexpr float kStrengthLimit = 4000.0f;
// 煙を入れる時に付ける、ごく小さい速さ（速さ 0 の注入は流れに触れない。ほぼ止まった速さで、置く所の風を止める）。
constexpr Vec3 kStill{0.0f, 0.001f, 0.0f};
// 現れる時に濃くなるまでの秒、引き込まれる時に細くなる割合。
constexpr float kAppearSeconds = 0.25f;
constexpr float kPulledThin = 0.6f;

void StopField(HIKARI::WorldView& world, SerpentMistFluidState& state) {
    if (state.fieldVfx.IsValid())
        world.GetVfx().Stop(state.fieldVfx);
    state.fieldVfx = {};
    state.placed = false;
}

void Emit(HIKARI::WorldView& world, HIKARI::GameProjectObjectHandle owner, SerpentMistFluidState& state, uint64_t id,
          Vec3 position, float radius, float strength, float heat) {
    if (strength <= 0.0f || radius <= 0.0f)
        return;
    HIKARI::GameProjectFluidInteraction emit{};
    emit.kind = HIKARI::GameProjectFluidInteractionKind::Emit;
    emit.position = position;
    emit.extents = {radius, std::max(heat, 0.0f), 0.0f};
    emit.direction = kStill;
    emit.strength = std::min(strength, kStrengthLimit);
    emit.channels = FluidChannels::kFog;
    FluidSubmit::Send(world, owner, id, emit, state.accepted);
}

} // namespace

float SerpentMistFluid::Cover(const SerpentLook& look, Vec3 position) {
    const SerpentMistFluidState& state = look.state.mistFluid;
    if (!state.placed || !state.fieldVfx.IsValid())
        return 0.0f;
    const float edge = std::max(look.mistFieldEdge, 1.0f);
    const Vec3 local = Difference(position, state.center);
    const float x = (look.mistFieldSize.x * 0.5f - std::fabs(local.x)) / edge;
    const float y = (look.mistFieldSize.y * 0.5f - std::fabs(local.y)) / edge;
    const float z = (look.mistFieldSize.z * 0.5f - std::fabs(local.z)) / edge;
    // 面のすぐ内側（edge の半分）までは 0、そこから edge の所で 1。
    return Smoothstep(std::min(x, std::min(y, z)) * 2.0f - 1.0f);
}

void SerpentMistFluid::Step(HIKARI::WorldView& world, HIKARI::ObjectView owner, const SerpentState* serpent,
                            SerpentLook& look, float dt) {
    SerpentMistFluidState& state = look.state.mistFluid;
    dt = std::max(dt, 0.0f);
    bool any = false;
    if (serpent != nullptr && look.lookEnabled && serpent->mode == SerpentMode::Chase)
        for (const SerpentMist& mist : serpent->mists)
            any = any || (mist.phase != SerpentMistPhase::None && mist.phase != SerpentMistPhase::Absorbed);
    state.idleSeconds = any ? 0.0f : state.idleSeconds + dt;
    Vec3 player{};
    Vec3 playerVelocity{};
    bool playerKnown = false;
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView object, Player&) {
        HIKARI::GameProjectTransform transform{};
        if (!playerKnown && object.GetWorldTransform(transform)) {
            playerKnown = true;
            player = transform.position;
        }
    });
    const bool wanted = look.mistFieldEffect.IsSet() && playerKnown && serpent != nullptr &&
                        serpent->mode == SerpentMode::Chase &&
                        (any || (state.fieldVfx.IsValid() && state.idleSeconds < kLingerSeconds));
    if (!wanted) {
        StopField(world, state);
        return;
    }

    // 域：プレイヤーの少し先へ。狙いが進む速さをならして先に進めてから、ずれを縮める（体に付いて動く域と同じ）。
    if (state.placed && dt > 1.0e-5f)
        playerVelocity = Scale(Difference(player, state.target), 1.0f / dt);
    if (!state.placed || Length(Difference(player, state.center)) > kSnapMeters + look.mistFieldAhead * 60.0f) {
        state.center = player;
        state.velocity = {};
        state.placed = true;
    } else {
        if (Length(playerVelocity) < kSnapMeters / std::max(dt, 1.0e-3f))
            state.velocity = Lerp(state.velocity, playerVelocity, ExpFollow(dt, kVelocitySeconds));
        const Vec3 aim = Add(player, Scale(state.velocity, std::max(look.mistFieldAhead, 0.0f)));
        state.center = Add(state.center, Scale(state.velocity, dt));
        state.center = Lerp(state.center, aim, ExpFollow(dt, kFollowSeconds));
    }
    state.target = player;
    HIKARI::GameProjectTransform transform{};
    transform.position = state.center;
    transform.rotation = Quat{0.0f, 0.0f, 0.0f, 1.0f};
    transform.scale = {1.0f, 1.0f, 1.0f};
    const HIKARI::GameProjectVfxParameterOverrides parameters{};
    const bool playing = state.fieldVfx.IsValid();
    if (!VfxPlayback::PlayOrUpdate(world, state.fieldVfx, look.mistFieldEffect, transform, parameters) && playing)
        state.fieldVfx = {};
    if (!state.fieldVfx.IsValid())
        return;

    state.accepted = true;
    const HIKARI::GameProjectObjectHandle handle = owner.GetHandle();
    for (size_t slot = 0; slot < kSerpentMistCapacity; ++slot) {
        const SerpentMist& mist = serpent->mists[slot];
        if (mist.phase == SerpentMistPhase::None || mist.phase == SerpentMistPhase::Absorbed || mist.radius <= 0.0f)
            continue;
        const float cover = Cover(look, mist.position);
        if (cover <= 0.0f)
            continue;
        float amount = cover;
        float size = 1.0f;
        switch (mist.phase) {
        case SerpentMistPhase::Fly: amount *= Clamp01(mist.phaseSeconds / kAppearSeconds); break;
        case SerpentMistPhase::Pulled:
            size = 1.0f - kPulledThin * Clamp01(mist.pull);
            amount *= 1.0f - 0.5f * Clamp01(mist.pull);
            break;
        case SerpentMistPhase::Burst: {
            // 弾けた時：一度だけ外へ押し、その後は入れない（残った煙が広がって消える）。
            if (state.burstSerial[slot] != mist.serial) {
                state.burstSerial[slot] = mist.serial;
                FluidSubmit::Send(world, handle, kBurstBase + slot,
                                  FluidSubmit::Push(HIKARI::GameProjectFluidInteractionKind::Impulse, mist.position,
                                                    mist.radius * 2.2f, {}, look.mistFluidBurstPush,
                                                    FluidChannels::kFog),
                                  state.accepted);
            }
            amount = 0.0f;
            break;
        }
        case SerpentMistPhase::Fade:
            amount *= 1.0f - Clamp01(mist.phaseSeconds / std::max(look.mistFadeSeconds, 0.05f));
            break;
        default: break;
        }
        if (amount <= 0.0f)
            continue;
        // 通った所に、中心で mistFluidDensity の煙が残る強さ（速いほど強く入れる）。
        const float radius = std::max(mist.radius * look.mistRadiusScale * look.mistFluidRadius * size, 0.3f);
        const float pace = std::max(Length(mist.velocity), kMinPassSpeed);
        const float strength = look.mistFluidDensity * pace / (2.0f * radius * kFalloffMean) * amount;
        Emit(world, handle, state, kSmokeBase + slot, mist.position, radius, strength, 0.2f);
        if (look.mistFluidCore > 0.0f)
            Emit(world, handle, state, kCoreBase + slot, mist.position, radius * look.mistFluidCore, strength * 0.6f,
                 look.mistFluidCoreHeat);
    }
}

} // namespace Project_TD2_2
