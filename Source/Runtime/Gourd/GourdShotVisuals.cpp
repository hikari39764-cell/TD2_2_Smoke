#include "GourdShotVisuals.h"

#include <algorithm>
#include <cmath>

#include "HIKARI/Project/VfxView.h"
#include "../Common/FluidSubmit.h"
#include "../Common/GameLog.h"
#include "../Common/TraceInterval.h"
#include "../Common/VectorMath.h"
#include "../Common/VfxParameters.h"
#include "../Common/VfxPlayback.h"
#include "GourdShotRules.h"

namespace Project_TD2_2 {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;
// SDK の上限から地面霧と他のゲーム表現の枠を引いた、安全上の予算。
constexpr uint32_t kFluidBudget = 24;
constexpr uint64_t kMuzzleImpulseId = 100;
constexpr uint64_t kGroundPushInstanceBase = 300;
// 足元の霧を外へ押す向きの数。向きのある押しを輪に並べる（向きの無い膨張は、上にある炎の域まで持ち上げて潰す）。
constexpr int kGroundPushCount = 6;
using VectorMath::kTau;
// 弾が足元の霧を割る力の提出 ID（弾 1 つにつき左右 2 個）と、外向きに対する前向きの割合。
constexpr uint64_t kWakeInstanceBase = 700;
constexpr float kWakeForwardShare = 0.6f;

void StopHandle(HIKARI::WorldView& world, GourdShot& shot, HIKARI::GameProjectVfxPlaybackHandle& handle) {
    if (handle.IsValid()) {
        const auto vfx = world.GetVfx();
        if (vfx.IsActive(handle))
            shot.vfxAccepted = vfx.Stop(handle) && shot.vfxAccepted;
        handle = {};
    }
}

bool IsLive(HIKARI::WorldView& world, const HIKARI::GameProjectVfxPlaybackHandle& handle) {
    return handle.IsValid() && world.GetVfx().IsActive(handle);
}

size_t CountLiveDomains(HIKARI::WorldView& world, const GourdShot& shot) {
    size_t live = 0;
    for (const auto& handle : shot.muzzleLive)
        live += IsLive(world, handle) ? 1 : 0;
    for (const auto& handle : shot.impactLive)
        live += IsLive(world, handle) ? 1 : 0;
    for (const auto& projectile : shot.projectiles)
        live += (IsLive(world, projectile.shell) ? 1 : 0) + (IsLive(world, projectile.staleShell) ? 1 : 0);
    return live;
}

// 確認の順は古い爆発、再利用済みの域、冷却中の弾、砲口。飛んでいる弾の域は止めない。
bool StopOldest(HIKARI::WorldView& world, GourdShot& shot) {
    bool stoppedImpact = false;
    for (size_t k = 0; k < shot.impactLive.size(); ++k) {
        auto& handle = shot.impactLive[(shot.impactLiveCursor + k) % shot.impactLive.size()];
        if (IsLive(world, handle)) {
            StopHandle(world, shot, handle);
            stoppedImpact = true;
            break;
        }
    }
    // 古い爆発を止めた回でも、再利用済みの域があれば同時に止める。
    GourdProjectile* oldest = nullptr;
    for (auto& projectile : shot.projectiles) {
        if (IsLive(world, projectile.staleShell)) {
            StopHandle(world, shot, projectile.staleShell);
            return true;
        }
        if (!projectile.active && IsLive(world, projectile.shell) && (oldest == nullptr || projectile.id < oldest->id))
            oldest = &projectile;
    }
    if (stoppedImpact)
        return true;
    if (oldest != nullptr) {
        oldest->fadeFramesLeft = 0;
        oldest->flashFramesLeft = 0;
        StopHandle(world, shot, oldest->shell);
        return true;
    }
    for (auto& handle : shot.muzzleLive) {
        if (IsLive(world, handle)) {
            StopHandle(world, shot, handle);
            return true;
        }
    }
    return false;
}

void MakeRoom(HIKARI::WorldView& world, GourdShot& shot, size_t incoming) {
    const size_t budget = kGourdShotDomainBudget - std::min(shot.reservedDomains, kGourdShotDomainBudget - 1);
    while (CountLiveDomains(world, shot) + incoming > budget) {
        if (!StopOldest(world, shot))
            return;
    }
}

// 再生する資産と、その倍率（源の大きさ）。
struct EffectChoice {
    const HIKARI::VfxAsset* asset = nullptr;
    float scale = 0.0f;
};

// 火弾は火弾用の資産と倍率で出す。火弾用の資産が空なら、ふだんの資産と倍率で出す（見た目が消えないように）。
EffectChoice Choose(bool fire, const HIKARI::VfxAsset& normal, float normalScale, const HIKARI::VfxAsset& fireAsset,
                    float fireScale) {
    if (fire && fireAsset.IsSet())
        return {&fireAsset, fireScale};
    return {&normal, normalScale};
}

EffectChoice ChooseBurst(const GourdShot& shot, const GourdShotBurst& burst) {
    switch (burst.kind) {
    case GourdBurstKind::Muzzle:
        return Choose(burst.fire, shot.muzzleEffect, shot.muzzleScale, shot.fireMuzzleEffect, shot.fireMuzzleScale);
    case GourdBurstKind::Impact:
        return Choose(burst.fire, shot.impactEffect, shot.impactScale, shot.fireImpactEffect, shot.fireImpactScale);
    case GourdBurstKind::FireStart: break;
    }
    return {&shot.fireStartEffect, shot.fireStartScale};
}

void UpdateEffect(HIKARI::WorldView& world, HIKARI::ObjectView object, GourdShot& shot,
                  HIKARI::GameProjectVfxPlaybackHandle& handle, const HIKARI::VfxAsset& asset,
                  const HIKARI::GameProjectTransform& transform,
                  const HIKARI::GameProjectVfxParameterOverrides& parameters) {
    const auto vfx = world.GetVfx();
    if (handle.IsValid() && !vfx.IsActive(handle))
        handle = {};
    if (!handle.IsValid()) {
        HIKARI::GameProjectVfxPlayRequest play{};
        play.asset = VfxPlayback::Reference(asset);
        play.ownerObjectHandle = object.GetHandle().value;
        play.transform = transform;
        play.loopMode = HIKARI::GameProjectVfxLoopMode::Loop;
        play.parameters = parameters;
        handle = vfx.Play(play);
        shot.vfxAccepted = handle.IsValid() && shot.vfxAccepted;
    }
    if (handle.IsValid()) {
        HIKARI::GameProjectVfxUpdateRequest update{};
        update.updateTransform = 1;
        update.updateParameters = 1;
        update.transform = transform;
        update.parameters = parameters;
        // 固定弾道が位置の唯一の持ち主。速度による二重移動をさせない。
        const bool velocityAccepted = vfx.SetVelocity(handle, {});
        const bool updateAccepted = vfx.Update(handle, update);
        shot.vfxAccepted = velocityAccepted && updateAccepted && shot.vfxAccepted;
    }
}

void UpdateShell(HIKARI::WorldView& world, HIKARI::ObjectView object, GourdShot& shot, GourdProjectile& projectile) {
    StopHandle(world, shot, projectile.staleShell);
    const bool lingering = !projectile.active && projectile.fadeFramesLeft > 0;
    // 火弾は、同じ入力（input.fly・input.flash）を持つ火弾用の資産で出す。弾 1 発に域 1 つなのは変わらない。
    const EffectChoice effect =
        Choose(projectile.fire, shot.shellEffect, shot.shellScale, shot.fireShellEffect, shot.fireShellScale);
    if ((!projectile.active && !lingering) || !effect.asset->IsSet() || effect.scale <= 0.0f) {
        StopHandle(world, shot, projectile.shell);
        return;
    }
    // 弾と炎が同じ速さで大きく薄くなるよう、弾の半径と濃さを炎に渡す。
    const float scale = effect.scale * projectile.radius / std::max(shot.projectileRadius, 0.01f);
    HIKARI::GameProjectTransform transform{};
    transform.position = projectile.position;
    transform.rotation = VectorMath::RotationFromXAxis(projectile.direction);
    transform.scale = {scale, scale, scale};
    HIKARI::GameProjectVfxParameterOverrides parameters{};
    // 止まった後は燃料を切り、命中なら数 F だけ熱い閃きを弾く。域はすぐ止めるので、明るい塊が残らない。
    VfxParameters::SetFloat(parameters, "input.fly", projectile.active ? projectile.densityScale : 0.0f);
    VfxParameters::SetFloat(parameters, "input.flash", lingering && projectile.flashFramesLeft > 0 ? 1.0f : 0.0f);
    if (!IsLive(world, projectile.shell))
        MakeRoom(world, shot, 1);
    UpdateEffect(world, object, shot, projectile.shell, *effect.asset, transform, parameters);
}

void PlayBurst(HIKARI::WorldView& world, HIKARI::ObjectView object, GourdShot& shot, const GourdShotBurst& burst) {
    const EffectChoice effect = ChooseBurst(shot, burst);
    const float scale = effect.scale * burst.scale;
    if (!effect.asset->IsSet() || scale <= 0.0f)
        return;
    const bool impact = burst.kind == GourdBurstKind::Impact;
    HIKARI::GameProjectVfxPlayRequest play{};
    play.asset = VfxPlayback::Reference(*effect.asset);
    play.ownerObjectHandle = object.GetHandle().value;
    play.transform.position = burst.position;
    // 砲口の火の輪と、火弾の始まりの合図は口の向く先（資産の +X）。爆発は世界の向きのまま（炎と煤が上へ昇る）。
    if (!impact)
        play.transform.rotation = VectorMath::RotationFromXAxis(burst.direction);
    play.transform.scale = {scale, scale, scale};
    play.randomSeed = static_cast<uint32_t>(shot.burstsPlayed);
    play.loopMode = HIKARI::GameProjectVfxLoopMode::OneShot;
    // 同時に残す数を決めた枠に入れる。枠が埋まっていたら、いちばん古い再生を止めてから出す
    // （速い連射で流体域の上限を超えて、場の霧が描かれなくなるのを防ぐ）。
    auto& slot = impact ? shot.impactLive[shot.impactLiveCursor++ % shot.impactLive.size()]
                        : shot.muzzleLive[shot.muzzleLiveCursor++ % shot.muzzleLive.size()];
    StopHandle(world, shot, slot);
    MakeRoom(world, shot, 1);
    slot = world.GetVfx().Play(play);
    shot.vfxAccepted = slot.IsValid() && shot.vfxAccepted;
    ++shot.burstsPlayed;
}

void SubmitFluid(HIKARI::WorldView& world, HIKARI::ObjectView object, GourdShot& shot, uint32_t& total, uint64_t id,
                 HIKARI::GameProjectFluidInteractionKind kind, Vec3 position, float radius, float strength,
                 Vec3 direction = {}) {
    if (strength <= 0.0f)
        return;
    if (total >= kFluidBudget) {
        ++shot.droppedVisuals;
        return;
    }
    const auto interaction = FluidSubmit::Push(kind, position, radius, direction, strength);
    FluidSubmit::Send(world, object.GetHandle(), id, interaction, shot.fluidAccepted);
    ++total;
    ++shot.fluidSubmissions;
}

} // namespace

void GourdShotVisuals::QueueBurst(GourdShot& shot, GourdBurstKind kind, bool fire, Vec3 position, Vec3 direction,
                                  float scale) {
    // 予約は輪で持つ。あふれたら一番古い予約を捨てる（同時 8 弾の命中まで収まる）。
    auto& burst = shot.bursts[shot.burstCursor % kGourdBurstCapacity];
    ++shot.burstCursor;
    if (burst.pending)
        ++shot.droppedVisuals;
    burst.pending = true;
    burst.kind = kind;
    burst.fire = fire;
    burst.position = position;
    burst.direction = VectorMath::Normalize(direction, {0.0f, 1.0f, 0.0f});
    burst.scale = scale;
}

void GourdShotVisuals::Update(HIKARI::WorldView& world, HIKARI::ObjectView object, GourdShot& shot) {
    // 他の表現が流体域を使い始めたら、新しく撃たなくても枠の中へ収める。予約は毎フレーム入れ直してもらう。
    if (shot.reservedDomains > 0)
        MakeRoom(world, shot, 0);
    for (auto& projectile : shot.projectiles) {
        projectile.waitingForVisualUpdate = false;
        UpdateShell(world, object, shot, projectile);
    }
    for (auto& burst : shot.bursts) {
        if (!burst.pending)
            continue;
        PlayBurst(world, object, shot, burst);
        burst.pending = false;
    }
    shot.reservedDomains = 0;
    if (TraceInterval::Due(shot.traceEveryFrames, shot.processedTick)) {
        GameLog::InfoBounded<192>("GourdShot", "Effects tick=%llu sourceCount=%u bursts=%llu vfxAccepted=%d",
                                  static_cast<unsigned long long>(shot.processedTick), 0u,
                                  static_cast<unsigned long long>(shot.burstsPlayed),
                                  static_cast<int>(shot.vfxAccepted));
    }
}

void GourdShotVisuals::Render(HIKARI::WorldView& world, HIKARI::ObjectView object, GourdShot& shot, uint32_t& total) {
    using Kind = HIKARI::GameProjectFluidInteractionKind;
    shot.fluidSubmissions = 0;
    if (shot.muzzlePending) {
        SubmitFluid(world, object, shot, total, kMuzzleImpulseId, Kind::Impulse, shot.muzzlePosition, shot.muzzleRadius,
                    shot.muzzleStrength, shot.muzzleDirection);
        shot.muzzlePending = false;
    }
    for (size_t i = 0; i < shot.projectiles.size(); ++i) {
        const auto& projectile = shot.projectiles[i];
        // 飛んでいる弾の真下で、足元の霧を左右へ割る（弾道に沿って溝ができる）。
        if (projectile.active && projectile.groundClearance >= 0.0f && shot.shellWakeStrength > 0.0f) {
            const Vec3 forward =
                VectorMath::Normalize({projectile.direction.x, 0.0f, projectile.direction.z}, {0.0f, 0.0f, 1.0f});
            const Vec3 right = VectorMath::FlatLeft(forward);
            const Vec3 ground{projectile.position.x,
                              projectile.position.y - projectile.groundClearance + shot.impactGroundOffset,
                              projectile.position.z};
            for (int side = -1; side <= 1; side += 2) {
                const Vec3 outward = VectorMath::Scale(right, static_cast<float>(side));
                SubmitFluid(world, object, shot, total, kWakeInstanceBase + i * 2 + (side > 0 ? 1 : 0), Kind::Force,
                            VectorMath::Add(ground, VectorMath::Scale(outward, shot.shellWakeSpread)),
                            shot.shellWakeRadius, shot.shellWakeStrength,
                            VectorMath::Normalize(
                                VectorMath::Add(outward, VectorMath::Scale(forward, kWakeForwardShare)), outward));
            }
        }
    }
    for (size_t i = 0; i < shot.groundPushes.size(); ++i) {
        auto& push = shot.groundPushes[i];
        if (!push.pending)
            continue;
        // 爆ぜた点の真下から六方へ押し、足元に広がる輪を作る。
        const float reach = shot.impactRadius * 0.5f;
        for (int k = 0; k < kGroundPushCount; ++k) {
            const float angle = kTau * static_cast<float>(k) / static_cast<float>(kGroundPushCount);
            const Vec3 outward{std::cos(angle), 0.0f, std::sin(angle)};
            SubmitFluid(world, object, shot, total,
                        kGroundPushInstanceBase + i * kGroundPushCount + static_cast<uint64_t>(k), Kind::Impulse,
                        VectorMath::Add(push.position, VectorMath::Scale(outward, reach)), reach,
                        shot.impactStrength * push.scale, outward);
        }
        push.pending = false;
    }
    if (TraceInterval::Due(shot.traceEveryFrames, shot.processedTick)) {
        GameLog::InfoBounded<256>(
            "GourdShot",
            "Visual tick=%llu active=%u fluidSubmissions=%u totalShotFluid=%u dropped=%u vfxAccepted=%d "
            "fluidAccepted=%d",
            static_cast<unsigned long long>(shot.processedTick), GourdShotRules::GetActiveProjectileCount(shot),
            shot.fluidSubmissions, total, shot.droppedVisuals, static_cast<int>(shot.vfxAccepted),
            static_cast<int>(shot.fluidAccepted));
    }
}

void GourdShotVisuals::Stop(HIKARI::WorldView& world, GourdShot& shot) {
    for (auto& projectile : shot.projectiles) {
        StopHandle(world, shot, projectile.shell);
        StopHandle(world, shot, projectile.staleShell);
    }
    for (auto& burst : shot.bursts)
        burst.pending = false;
    for (auto& handle : shot.muzzleLive)
        StopHandle(world, shot, handle);
    for (auto& handle : shot.impactLive)
        StopHandle(world, shot, handle);
}

} // namespace Project_TD2_2
