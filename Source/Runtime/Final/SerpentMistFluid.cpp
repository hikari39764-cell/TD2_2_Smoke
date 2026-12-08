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
constexpr uint64_t kBreathBase = 360u;
constexpr uint64_t kBreathCoreBase = 370u;
// ブレスの地面を這う煙：口の側の、熱い芯を入れる所まで（届く長さに対する割合）と、先の端での太さ（口の側に対する倍率）、
// 口の側と先の端で薄れる幅（進みに対する割合）。
constexpr float kBreathHotShare = 0.35f;
constexpr float kBreathSwell = 2.2f;
constexpr float kBreathEdge = 0.12f;
// 細い筋：強さを決める時の速さの下限 (m/秒)。
constexpr float kWispMinSpeed = 2.0f;
// 煙弾の玉のエフェクトの大きさの基準の半径 (m)。
constexpr float kBallRadius = 2.4f;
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

void StopBall(HIKARI::WorldView& world, HIKARI::GameProjectVfxPlaybackHandle& handle) {
    if (handle.IsValid())
        world.GetVfx().Stop(handle);
    handle = {};
}

// 島の上の戦いの煙弾：飛んでいる玉にエフェクトを付け、弾けた時に 1 度、弾けるエフェクトを出す（域の中かどうかに
// 関わらない）。
void StepBalls(HIKARI::WorldView& world, const SerpentState* serpent, SerpentLook& look) {
    SerpentMistFluidState& state = look.state.mistFluid;
    const bool arena = serpent != nullptr && look.lookEnabled && serpent->mode == SerpentMode::Arena;
    for (size_t slot = 0; slot < kSerpentMistCapacity; ++slot) {
        HIKARI::GameProjectVfxPlaybackHandle& handle = state.ballVfx[slot];
        if (!arena) {
            StopBall(world, handle);
            continue;
        }
        const SerpentMist& mist = serpent->mists[slot];
        const bool ball = mist.look == SerpentMistLook::Ball && mist.radius > 0.0f;
        if (ball && mist.phase == SerpentMistPhase::Burst && state.burstShown[slot] != mist.serial) {
            state.burstShown[slot] = mist.serial;
            if (look.mistBurstEffect.IsSet())
                (void)VfxPlayback::PlayOneShot(world, look.mistBurstEffect, mist.position,
                                               std::max(look.mistBurstScale, 0.1f) * mist.radius / kBallRadius);
        }
        const bool flying = ball && look.mistBallEffect.IsSet() &&
                            (mist.phase == SerpentMistPhase::Fly || mist.phase == SerpentMistPhase::Pulled);
        if (!flying) {
            StopBall(world, handle);
            continue;
        }
        // 引き込まれる間は、小さくなる。
        const float size = mist.phase == SerpentMistPhase::Pulled ? 1.0f - kPulledThin * Clamp01(mist.pull) : 1.0f;
        const float scale = std::max(look.mistBallScale, 0.1f) * mist.radius / kBallRadius * size;
        HIKARI::GameProjectTransform transform{};
        transform.position = mist.position;
        transform.rotation = Quat{0.0f, 0.0f, 0.0f, 1.0f};
        transform.scale = {scale, scale, scale};
        const HIKARI::GameProjectVfxParameterOverrides parameters{};
        const bool playing = handle.IsValid();
        if (!VfxPlayback::PlayOrUpdate(world, handle, look.mistBallEffect, transform, parameters) && playing)
            handle = {};
    }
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
    emit.channels = FluidChannels::kSerpentMist;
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
    StepBalls(world, serpent, look);
    bool any = false;
    // 技の煙の域は、追跡戦だけで使う。島の上の戦いの煙と火は、場の霧の域と火の域へ足す（この域はプレイヤーに付いて
    // 動くので、動くたびに中の煙が揺れ、粗い刻みで進むので、落ちた煙がかくかく動いて見える）。
    const bool fighting = serpent != nullptr && serpent->mode == SerpentMode::Chase;
    // ブレスを吐いている間（とその名残）も、域を出しておく（地面を這う煙を入れる）。
    const float breath = fighting && serpent->mode == SerpentMode::Arena ? Clamp01(serpent->breath) : 0.0f;
    if (fighting && look.lookEnabled) {
        for (const SerpentMist& mist : serpent->mists)
            any = any || (mist.phase != SerpentMistPhase::None && mist.phase != SerpentMistPhase::Absorbed);
        any = any || breath > 0.0f;
    }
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
                        fighting &&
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
                                                    FluidChannels::kSerpentMist),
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
        // 細い筋（漏れる煙・口へ引かれる煙）：細い球を、進む速さに合わせた強さで入れる（昇りながら揺らぐ細い煙になる。
        // 太い球を止まったまま入れると、丸い煙の玉になる）。
        if (mist.look == SerpentMistLook::Wisp) {
            const float thin = std::max(mist.radius * std::max(look.mistWispRadius, 0.05f) * size, 0.15f);
            const float pace = std::max(Length(mist.velocity), kWispMinSpeed);
            Emit(world, handle, state, kSmokeBase + slot, mist.position, thin,
                 look.mistWispDensity * pace / (2.0f * thin * kFalloffMean) * amount, 0.25f);
            continue;
        }
        // 島の上の戦いの煙弾で、玉のエフェクトがある時は、流体の煙は細く薄い尾だけにする（玉はエフェクトが見せる）。
        const bool ball = serpent->mode == SerpentMode::Arena && look.mistBallEffect.IsSet();
        const float share = ball ? std::max(look.mistBallSmoke, 0.0f) : 1.0f;
        // 通った所に、中心で mistFluidDensity の煙が残る強さ（速いほど強く入れる）。
        const float radius = std::max(mist.radius * look.mistRadiusScale * look.mistFluidRadius * size *
                                          (ball ? std::max(look.mistBallSmokeRadius, 0.1f) : 1.0f),
                                      0.3f);
        const float pace = std::max(Length(mist.velocity), kMinPassSpeed);
        const float strength = look.mistFluidDensity * share * pace / (2.0f * radius * kFalloffMean) * amount;
        Emit(world, handle, state, kSmokeBase + slot, mist.position, radius, strength, 0.2f);
        // 光る芯（域の光の色は雷の紫）：玉のエフェクトが火を見せる時は入れない。
        if (look.mistFluidCore > 0.0f && !ball)
            Emit(world, handle, state, kCoreBase + slot, mist.position, radius * look.mistFluidCore, strength * 0.6f,
                 look.mistFluidCoreHeat);
    }

    // ブレス：口先から吐く向きへ、煙を置く点が続けて滑って行く（通った所に黒い煙の帯が残る）。breathTouch の所で
    // 地面に着き、その先は地面を這う。口の側は中が熱く光り、先へ行くほど太く、冷えて黒くなる。
    const int streams = std::clamp(look.breathGroundStreams, 0, 8);
    if (breath > 0.0f && streams > 0 && serpent->breathReach > 1.0f) {
        const float reach = serpent->breathReach;
        const float speed = std::max(look.breathGroundSpeed, 1.0f);
        state.breathPhase = std::fmod(state.breathPhase + speed * dt / reach, 1.0f);
        const Vec3 axis = Normalize(serpent->breathAxis, Vec3{0.0f, 0.0f, 1.0f});
        const Vec3 flat = Normalize(Vec3{axis.x, 0.0f, axis.z}, axis);
        const float touchAlong = std::clamp(serpent->breathTouch, 1.0f, reach);
        const Vec3 touch = Add(serpent->breathMouth, Scale(axis, touchAlong));
        for (int k = 0; k < streams; ++k) {
            const float along = std::fmod(state.breathPhase + static_cast<float>(k) / static_cast<float>(streams), 1.0f);
            const float s = along * reach;
            const Vec3 at = s <= touchAlong ? Add(serpent->breathMouth, Scale(axis, s))
                                            : Add(touch, Scale(flat, s - touchAlong));
            const float cover = Cover(look, at);
            if (cover <= 0.0f)
                continue;
            // 口の側と先の端で薄れる（点が口へ戻る時に、濃い煙が跳ばない）。
            const float fade = Smoothstep(along / kBreathEdge) * Smoothstep((1.0f - along) / kBreathEdge);
            const float radius = std::max(look.breathGroundRadius, 0.2f) * Lerp(1.0f, kBreathSwell, along);
            const float strength =
                look.breathGroundDensity * speed / (2.0f * radius * kFalloffMean) * breath * fade * cover;
            HIKARI::GameProjectFluidInteraction emit{};
            emit.kind = HIKARI::GameProjectFluidInteractionKind::Emit;
            emit.position = at;
            emit.extents = {radius, 0.25f, 0.0f};
            emit.direction = Scale(s <= touchAlong ? axis : flat, speed * 0.5f);
            emit.strength = std::min(strength, kStrengthLimit);
            emit.channels = FluidChannels::kSerpentMist;
            FluidSubmit::Send(world, handle, kBreathBase + static_cast<uint64_t>(k), emit, state.accepted);
            if (along < kBreathHotShare && look.breathGroundHeat > 0.0f) {
                emit.extents = {radius * 0.5f, look.breathGroundHeat, 0.0f};
                emit.strength = std::min(strength * 0.5f, kStrengthLimit);
                FluidSubmit::Send(world, handle, kBreathCoreBase + static_cast<uint64_t>(k), emit, state.accepted);
            }
        }
    }
}

} // namespace Project_TD2_2
