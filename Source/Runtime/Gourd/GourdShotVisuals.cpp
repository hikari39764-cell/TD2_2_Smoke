#include "GourdShotVisuals.h"

#include <algorithm>
#include <cmath>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Project/VfxView.h"
#include "../Common/FluidSubmit.h"
#include "../Common/GameLog.h"
#include "../Common/TraceInterval.h"
#include "../Common/VectorMath.h"
#include "../Common/VfxParameters.h"
#include "../Common/ComponentLookup.h"
#include "../Common/VfxPlayback.h"
#include "GourdComponent.h"
#include "GourdRules.h"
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
// 溜めの間、足元の霧をひょうたんの口へ引き寄せる力の提出 ID と数、輪を置く高さ（口から下へ。m）、力の球の半径（輪の
// 半径に対する倍率）、上向きの割合。
constexpr uint64_t kChargePullBase = 900;
constexpr int kChargePullCount = 6;
constexpr float kChargePullDrop = 0.8f;
constexpr float kChargePullSize = 0.9f;
constexpr float kChargePullLift = 0.35f;
// 最終段階（目覚めた砲撃）の間、砲撃の域の枠から引く数（大蛇の煙・場の霧と火の域が多く、描ける域は 1 フレーム 8 つまで）。
constexpr size_t kAwakenReservedDomains = 1;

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
    const size_t reserved = shot.reservedDomains + (GourdShotRules::IsAwakened(shot) ? kAwakenReservedDomains : 0u);
    const size_t budget = kGourdShotDomainBudget - std::min(reserved, kGourdShotDomainBudget - 1);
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
    // 目覚めた砲撃は、目覚めた砲撃の資産で出す（空なら、火弾の資産と倍率）。
    switch (burst.kind) {
    case GourdBurstKind::Muzzle:
        // 火を吸った後の目覚めた砲撃は、炎の色の資産（空なら、ふだんの目覚めた砲撃の資産）。
        if (burst.awakened && burst.fire && shot.awakenFireMuzzleEffect.IsSet())
            return {&shot.awakenFireMuzzleEffect, shot.awakenMuzzleScale};
        if (burst.awakened && shot.awakenMuzzleEffect.IsSet())
            return {&shot.awakenMuzzleEffect, shot.awakenMuzzleScale};
        return Choose(burst.fire || burst.awakened, shot.muzzleEffect, shot.muzzleScale, shot.fireMuzzleEffect,
                      shot.fireMuzzleScale);
    case GourdBurstKind::Impact:
        if (burst.awakened && burst.fire && shot.awakenFireImpactEffect.IsSet())
            return {&shot.awakenFireImpactEffect, shot.awakenImpactScale};
        if (burst.awakened && shot.awakenImpactEffect.IsSet())
            return {&shot.awakenImpactEffect, shot.awakenImpactScale};
        return Choose(burst.fire || burst.awakened, shot.impactEffect, shot.impactScale, shot.fireImpactEffect,
                      shot.fireImpactScale);
    case GourdBurstKind::FireStart: break;
    }
    return {&shot.fireStartEffect, shot.fireStartScale};
}

// 目覚めた砲撃の粒子の爆風（砲口・命中）を 1 度鳴らす。流体の域を持たない資産なので、砲撃の域の枠は使わない。
void PlayBlast(HIKARI::WorldView& world, HIKARI::ObjectView object, GourdShot& shot, const GourdShotBurst& burst) {
    const bool impact = burst.kind == GourdBurstKind::Impact;
    // 火を吸った弾の命中は、炎の色の資産と倍率で出す（空なら、ふだんの資産）。
    const bool flame = impact && burst.fire && shot.awakenFireImpactBlastEffect.IsSet();
    const HIKARI::VfxAsset& asset = flame    ? shot.awakenFireImpactBlastEffect
                                    : impact ? shot.awakenImpactBlastEffect
                                             : shot.awakenMuzzleBlastEffect;
    const float scale = (flame    ? shot.awakenFireImpactBlastScale
                         : impact ? shot.awakenImpactBlastScale
                                  : shot.awakenMuzzleBlastScale) *
                        burst.scale;
    if (burst.kind == GourdBurstKind::FireStart || !asset.IsSet() || scale <= 0.0f)
        return;
    HIKARI::GameProjectVfxPlayRequest play{};
    play.asset = VfxPlayback::Reference(asset);
    play.ownerObjectHandle = object.GetHandle().value;
    play.transform.position = burst.position;
    play.transform.scale = {scale, scale, scale};
    play.randomSeed = static_cast<uint32_t>(shot.burstsPlayed) + 977u;
    play.loopMode = HIKARI::GameProjectVfxLoopMode::OneShot;
    auto& slot = shot.blastLive[shot.blastCursor++ % shot.blastLive.size()];
    StopHandle(world, shot, slot);
    slot = world.GetVfx().Play(play);
    shot.vfxAccepted = slot.IsValid() && shot.vfxAccepted;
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
    // 目覚めた弾は、同じ入力を持つ粒子の火の玉の資産で出す（速い弾に流体の域は付いて来られない）。
    const bool comet = projectile.awakened && shot.awakenCometEffect.IsSet() && shot.awakenCometScale > 0.0f;
    // 火を吸った目覚めた弾は、炎の色の資産で出す（空なら、ふだんの目覚めた弾の資産）。
    const HIKARI::VfxAsset& cometAsset =
        projectile.fire && shot.awakenFireCometEffect.IsSet() ? shot.awakenFireCometEffect : shot.awakenCometEffect;
    const EffectChoice effect =
        comet ? EffectChoice{&cometAsset, shot.awakenCometScale}
              : Choose(projectile.fire || projectile.awakened, shot.shellEffect, shot.shellScale,
                       shot.fireShellEffect, shot.fireShellScale);
    if ((!projectile.active && !lingering) || !effect.asset->IsSet() || effect.scale <= 0.0f) {
        StopHandle(world, shot, projectile.shell);
        return;
    }
    // 弾と炎が同じ速さで大きく薄くなるよう、弾の半径と濃さを炎に渡す（目覚めた弾は、大きさを変えない）。
    const float scale = comet ? effect.scale : effect.scale * projectile.radius / std::max(shot.projectileRadius, 0.01f);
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
    // 粒子の爆風は、流体の資産を出さない時（大蛇への命中）にも出す。
    if (burst.awakened)
        PlayBlast(world, object, shot, burst);
    // 目覚めた弾の命中は、全画面の効果（当たった所から広がる屈折の輪）へも知らせる。
    if (burst.awakened && burst.kind == GourdBurstKind::Impact) {
        shot.awakenImpactAt = burst.position;
        shot.awakenImpactHead = burst.head;
        ++shot.awakenImpactSerial;
        // 大蛇に当たった瞬間に、砲口の炎を消す（すぐそばで当てると、砲口の炎が止めの間ずっと塊で残り、当たった所を隠す。
        // 遠くで当てた時は、もう消えている）。
        if (!burst.domain)
            for (auto& handle : shot.muzzleLive)
                StopHandle(world, shot, handle);
    }
    // 目覚めた砲撃の砲口の炎を出す時は、溜めの炎の域をすぐ止める（砲口・弾の域と重ねると、描ける域の数を超える）。
    if (burst.awakened && burst.kind == GourdBurstKind::Muzzle) {
        StopHandle(world, shot, shot.chargeVfx);
        shot.chargeLinger = -1.0f;
    }
    const EffectChoice effect = ChooseBurst(shot, burst);
    const float scale = effect.scale * burst.scale;
    if (!burst.domain || !effect.asset->IsSet() || scale <= 0.0f)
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

// 目覚めた瞬間に口から噴く炎の大きさ（目覚めた砲撃の砲口の炎に対する倍率）。
constexpr float kIgniteBurstScale = 1.6f;

// 溜めの間、ひょうたんの口へ、光る霧の筋が流れ込む（進みに合わせて強まる）。演出（目覚めのカット）が頼んだフレームは、
// その強さで流す。終わった後は、筋を止めて awakenChargeLingerSeconds だけ域を残す（残りが口へ吸われる）。域は使う間だけ
// 出す（同時に描ける流体の域には上限がある）。
void UpdateCharge(HIKARI::WorldView& world, HIKARI::ObjectView object, GourdShot& shot, float dt) {
    if (shot.igniteBurstPending) {
        // 目覚めた瞬間：口から、目覚めた砲撃の砲口の炎を噴く（次のフレームに出る）。
        shot.igniteBurstPending = false;
        ComponentLookup::ForEachOnObject<Gourd>(object, [&](HIKARI::ObjectView, Gourd& gourd) {
            GourdShotVisuals::QueueBurst(shot, GourdBurstKind::Muzzle, false, gourd.drawMouthPosition,
                                         gourd.drawAimDirection, kIgniteBurstScale, true, true);
        });
    }
    const float gather = shot.showGather;
    shot.showGather = 0.0f;
    const bool charging = GourdShotRules::IsAwakened(shot) && GourdShotRules::IsWindingUp(shot);
    const bool flowing = charging || gather > 0.0f;
    if (flowing)
        shot.chargeLinger = 0.0f;
    else if (shot.chargeLinger >= 0.0f)
        shot.chargeLinger += dt;
    if (shot.chargeLinger < 0.0f || shot.chargeLinger > shot.awakenChargeLingerSeconds ||
        !shot.awakenChargeEffect.IsSet() || shot.awakenChargeScale <= 0.0f) {
        shot.chargeLinger = -1.0f;
        StopHandle(world, shot, shot.chargeVfx);
        return;
    }
    Vec3 mouth{};
    Vec3 aim{0.0f, 0.0f, 1.0f};
    bool found = false;
    bool fire = false;
    ComponentLookup::ForEachOnObject<Gourd>(object, [&](HIKARI::ObjectView, Gourd& gourd) {
        mouth = gourd.drawMouthPosition;
        aim = gourd.drawAimDirection;
        fire = GourdRules::IsFireShot(gourd);
        found = true;
    });
    if (!found)
        return;
    // 火を吸った後は、炎の色の資産で出す。出している途中で替わったら、出し直す。
    const bool flame = fire && shot.awakenFireChargeEffect.IsSet();
    if (flame != shot.chargeFire) {
        StopHandle(world, shot, shot.chargeVfx);
        shot.chargeFire = flame;
    }
    const float frames = static_cast<float>(std::max(1, GourdShotRules::GetWindupFrames(shot)));
    const float progress =
        VectorMath::Clamp01(static_cast<float>(shot.processedTick - shot.beginTick) / frames);
    HIKARI::GameProjectTransform transform{};
    transform.position = mouth;
    transform.rotation = VectorMath::RotationFromXAxis(aim);
    transform.scale = {shot.awakenChargeScale, shot.awakenChargeScale, shot.awakenChargeScale};
    HIKARI::GameProjectVfxParameterOverrides parameters{};
    VfxParameters::SetFloat(parameters, "input.on",
                            VectorMath::Clamp01(std::max(charging ? 0.55f + 0.45f * progress : 0.0f, gather)));
    UpdateEffect(world, object, shot, shot.chargeVfx, flame ? shot.awakenFireChargeEffect : shot.awakenChargeEffect,
                 transform, parameters);
}

void SubmitFluid(HIKARI::WorldView& world, HIKARI::ObjectView object, GourdShot& shot, uint32_t& total, uint64_t id,
                 HIKARI::GameProjectFluidInteractionKind kind, Vec3 position, float radius, float strength,
                 Vec3 direction = {}) {
    // 第 3 段階の間は、場の霧を押さない（GourdShot::fogStill）。
    if (strength <= 0.0f || shot.fogStill)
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
                                  float scale, bool awakened, bool domain, bool head) {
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
    burst.awakened = awakened;
    burst.domain = domain;
    burst.head = head;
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
    UpdateCharge(world, object, shot, std::max(0.0f, HIKARI::Extend::CurrentFrame().gameDt));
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
        // 目覚めた砲撃は、足元の霧を大きく吹き飛ばす。
        const float blast = shot.lastShotAwakened ? std::max(shot.awakenMuzzleFogScale, 0.0f) : 1.0f;
        SubmitFluid(world, object, shot, total, kMuzzleImpulseId, Kind::Impulse, shot.muzzlePosition,
                    shot.muzzleRadius * blast, shot.muzzleStrength * blast, shot.muzzleDirection);
        shot.muzzlePending = false;
    }
    // 目覚めた砲撃の溜め：足元の霧を、まわりから口へ引き寄せる（進むほど強く）。
    if (shot.awakenChargePull > 0.0f && GourdShotRules::IsAwakened(shot) && GourdShotRules::IsWindingUp(shot)) {
        Vec3 mouth{};
        bool found = false;
        ComponentLookup::ForEachOnObject<Gourd>(object, [&](HIKARI::ObjectView, Gourd& gourd) {
            mouth = gourd.drawMouthPosition;
            found = true;
        });
        const float frames = static_cast<float>(std::max(1, GourdShotRules::GetWindupFrames(shot)));
        const float progress = VectorMath::Clamp01(static_cast<float>(shot.processedTick - shot.beginTick) / frames);
        const float ring = std::max(shot.awakenChargePullRadius, 0.5f);
        for (int k = 0; found && k < kChargePullCount; ++k) {
            const float angle = kTau * static_cast<float>(k) / static_cast<float>(kChargePullCount);
            const Vec3 outward{std::cos(angle), 0.0f, std::sin(angle)};
            const Vec3 at = VectorMath::Add(mouth, VectorMath::Add(VectorMath::Scale(outward, ring),
                                                                  Vec3{0.0f, -kChargePullDrop, 0.0f}));
            const Vec3 inward = VectorMath::Normalize(
                VectorMath::Add(VectorMath::Scale(outward, -1.0f), Vec3{0.0f, kChargePullLift, 0.0f}), outward);
            SubmitFluid(world, object, shot, total, kChargePullBase + static_cast<uint64_t>(k), Kind::Force, at,
                        ring * kChargePullSize, shot.awakenChargePull * (0.4f + 0.6f * progress), inward);
        }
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
    for (auto& handle : shot.blastLive)
        StopHandle(world, shot, handle);
    StopHandle(world, shot, shot.chargeVfx);
}

} // namespace Project_TD2_2
