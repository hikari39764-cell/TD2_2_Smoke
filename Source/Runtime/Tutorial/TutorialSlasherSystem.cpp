#include "TutorialSlasherSystem.h"

#include <algorithm>
#include <cmath>

#include "HIKARI/Extend/World.h"
#include "../Boss/BossMath.h"
#include "../Common/ComponentLookup.h"
#include "../Common/GameLog.h"
#include "../Common/GameSession.h"
#include "../Common/VectorMath.h"
#include "../Common/VfxParameters.h"
#include "../Common/VfxPlayback.h"
#include "../Gourd/GourdComponent.h"
#include "../Gourd/GourdRules.h"
#include "../Player/Player.h"
#include "../Player/PlayerRules.h"
#include "TutorialSlasher.h"
#include "TutorialSlashRules.h"

namespace Project_TD2_2 {
namespace {

using namespace VectorMath;
using Phase = TutorialSlash::Phase;

// エフェクトの入力（ボスの斬撃のエフェクトと同じ契約）。
constexpr const char* kFlyInput = "input.fly";
constexpr const char* kImpactInput = "input.impact";
constexpr const char* kGlowInput = "input.glow";
constexpr const char* kFaceInput = "input.face";
// カカシの煙のエフェクトの入力（ボスの胴の煙と同じ契約）。
constexpr const char* kAmountInput = "input.amount";
constexpr const char* kArmsInput = "input.arms";
constexpr const char* kHeatInput = "input.heat";
constexpr const char* kBurnInput = "input.burn";
// 噛んだ時の光の膨らみが引くまで (秒)。
constexpr float kBiteSeconds = 0.14f;

struct Scene {
    Player* player = nullptr;
    Vec3 playerPosition{};
    Gourd* gourd = nullptr;
};

Scene FindScene() {
    Scene scene{};
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView object, Player& player) {
        HIKARI::GameProjectTransform transform{};
        if (scene.player == nullptr && object.GetWorldTransform(transform)) {
            scene.player = &player;
            scene.playerPosition = transform.position;
        }
    });
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView, Gourd& gourd) {
        if (scene.gourd == nullptr)
            scene.gourd = &gourd;
    });
    return scene;
}

void LogSlash(const char* what, const TutorialSlasher& slasher, uint64_t tick) {
    GameLog::InfoBounded<192>("Tutorial", "Slash%s dodged=%d caught=%d struck=%d tick=%llu fire=%d fireCaught=%d", what,
                              slasher.dodged, slasher.caught, slasher.struck, static_cast<unsigned long long>(tick),
                              static_cast<int>(slasher.fireSlashes), slasher.fireCaught);
}

void BeginFade(TutorialSlash& slash, float seconds) {
    slash.phase = Phase::Fading;
    slash.fadeSeconds = seconds;
}

void Spawn(TutorialSlasher& slasher, Vec3 root, const Scene& scene, uint64_t tick) {
    TutorialSlash* slot = nullptr;
    for (TutorialSlash& slash : slasher.slashes) {
        if (slash.phase == Phase::Idle && !slash.handle.IsValid()) {
            slot = &slash;
            break;
        }
    }
    if (slot == nullptr)
        return;
    const Vec3 direction = TutorialSlashRules::FlatDirection(root, scene.playerPosition, {0.0f, 0.0f, 1.0f});
    TutorialSlash slash{};
    slash.phase = Phase::Flying;
    slash.direction = direction;
    slash.across = FlatLeft(direction);
    slash.velocity = Scale(direction, slasher.speed);
    slash.width = slasher.width;
    slash.position = Add(root, Scale(direction, slasher.spawnForward));
    slash.position.y = scene.playerPosition.y + slasher.aimHeight;
    slash.previousPosition = slash.position;
    slash.fire = slasher.fireSlashes;
    slash.seed = ++slasher.fired;
    *slot = slash;
    LogSlash("Fire", slasher, tick);
}

// 吸い込みに捕まえる（口の前の扇の中に刃の一番近い所がある）。
bool TryCatch(TutorialSlasher& slasher, TutorialSlash& slash, const Scene& scene) {
    if (scene.gourd == nullptr || !GourdRules::IsAbsorbing(*scene.gourd))
        return false;
    const Vec3 mouth = GourdRules::GetMouthPosition(*scene.gourd);
    const Vec3 closest = TutorialSlashRules::ClosestOnBlade(slash.position, slash.across, slash.width, mouth);
    if (!TutorialSlashRules::CanCatch(mouth, scene.gourd->aimDirection, closest, slasher.catchRange, slasher.catchAngle,
                                      slasher.catchNear))
        return false;
    slash.phase = Phase::Pulled;
    slash.pullFrom = slash.position;
    slash.pullWidth = slash.width;
    slash.pullTime = 0.0f;
    slash.bite = slasher.biteGlow;
    slash.velocity = {};
    GourdRules::NotifyBite(*scene.gourd, 1, slash.fire, closest);
    return true;
}

// 体に触れた：回避の無敵なら抜けた数に数えて飛ばし続け、そうでなければ HP を減らして砕く。
void TouchBody(TutorialSlasher& slasher, TutorialSlash& slash, const Scene& scene, uint64_t tick) {
    Player& player = *scene.player;
    if (PlayerRules::IsInvulnerable(player)) {
        slash.dodged = true;
        ++slasher.dodged;
        LogSlash("Dodge", slasher, tick);
        return;
    }
    const float amount = TutorialSlashRules::ClampedDamage(PlayerRules::GetHealth(player), player.maxHealth,
                                                           slasher.damage, slasher.minHealthShare);
    if (amount > 0.0f)
        (void)PlayerRules::ApplyDamage(player, amount, slash.direction, PlayerDamageKind::Stagger);
    ++slasher.struck;
    slash.impactSeconds = slasher.impactSeconds;
    slash.velocity = Scale(slash.velocity, slasher.hitSpeedScale);
    BeginFade(slash, slasher.fadeSeconds);
    LogSlash("Hit", slasher, tick);
}

void StepFlying(TutorialSlasher& slasher, TutorialSlash& slash, const Scene& scene, float dt, uint64_t tick) {
    slash.position = Add(slash.position, Scale(slash.velocity, dt));
    slash.travelled += slasher.speed * dt;
    if (TryCatch(slasher, slash, scene))
        return;
    if (scene.player != nullptr && PlayerRules::IsAlive(*scene.player) && !slash.dodged &&
        TutorialSlashRules::TouchesBody(slash.position, slash.across, slash.width, slasher.thickness,
                                        scene.playerPosition, slasher.playerHitLow, slasher.playerHitHigh,
                                        slasher.playerHitRadius)) {
        TouchBody(slasher, slash, scene, tick);
        if (slash.phase != Phase::Flying)
            return;
    }
    if (slash.travelled >= slasher.range)
        BeginFade(slash, slasher.fadeSeconds);
}

void StepPulled(TutorialSlasher& slasher, TutorialSlash& slash, const Scene& scene, float dt, uint64_t tick) {
    if (scene.gourd == nullptr) {
        BeginFade(slash, slasher.fadeSeconds);
        return;
    }
    Gourd& gourd = *scene.gourd;
    slash.pullTime += dt;
    const float t = Clamp01(slash.pullTime / std::max(0.001f, slasher.pullSeconds));
    slash.position = TutorialSlashRules::PullPosition(slash.pullFrom, GourdRules::GetMouthPosition(gourd), t);
    slash.width = slash.pullWidth * Lerp(1.0f, slasher.pullEndScale, t);
    slash.fly = slasher.pullFly * (1.0f - t);
    slash.pinch = Lerp(1.0f, slasher.pullPinch, t);
    GourdRules::NotifySwallowing(gourd);
    GourdRules::NotePull(gourd, t);
    if (t < 1.0f)
        return;
    (void)GourdRules::AddSmoke(gourd, slasher.absorbSmoke);
    GourdRules::NotifyCatch(gourd, 1, slash.fire, false);
    ++slasher.caught;
    // 炎の斬撃を吸い取った：ボスの炎の刃と同じく、ヒョウタンが火弾になる。
    if (slash.fire) {
        GourdRules::NotifyFireCatch(gourd, 1);
        ++slasher.fireCaught;
    }
    BeginFade(slash, slasher.fadeSeconds);
    LogSlash("Catch", slasher, tick);
}

void StepSlash(TutorialSlasher& slasher, TutorialSlash& slash, const Scene& scene, float dt, uint64_t tick) {
    slash.previousPosition = slash.position;
    slash.bite = std::max(0.0f, slash.bite - slasher.biteGlow * dt / kBiteSeconds);
    slash.impactSeconds = std::max(0.0f, slash.impactSeconds - dt);
    switch (slash.phase) {
    case Phase::Flying: StepFlying(slasher, slash, scene, dt, tick); break;
    case Phase::Pulled: StepPulled(slasher, slash, scene, dt, tick); break;
    case Phase::Fading:
        slash.position = Add(slash.position, Scale(slash.velocity, dt));
        slash.glow = std::max(0.0f, slash.glow - dt / std::max(0.001f, slasher.glowFadeSeconds));
        slash.fadeSeconds -= dt;
        if (slash.fadeSeconds <= 0.0f)
            slash.phase = Phase::Idle;
        break;
    case Phase::Idle: break;
    }
}

bool HasFreeSlot(const TutorialSlasher& slasher) {
    for (const TutorialSlash& slash : slasher.slashes) {
        if (slash.phase == Phase::Idle && !slash.handle.IsValid())
            return true;
    }
    return false;
}

// 姿勢を置く：置いた時の向きを自分の Z 軸まわりに傾け、それを上の軸まわりに回す。大きさは縦に伸び縮みさせる。
// 原点は足元なので、縮んでも伸びても足は地面に付いたまま。
void SetPose(HIKARI::ObjectView object, const TutorialSlasher& slasher, const TutorialSlashRules::SpinPose& pose) {
    HIKARI::GameProjectTransform transform{};
    if (!object.GetWorldTransform(transform))
        return;
    const float yawHalf = 0.5f * kTau * pose.turns;
    const Quat yaw{0.0f, std::sin(yawHalf), 0.0f, std::cos(yawHalf)};
    const float rollHalf = 0.5f * pose.tiltDegrees * kRadiansPerDegree;
    const Quat roll{0.0f, 0.0f, std::sin(rollHalf), std::cos(rollHalf)};
    transform.rotation = Multiply(yaw, Multiply(slasher.homeRotation, roll));
    const Vec3 shape = TutorialSlashRules::StretchScale(pose.stretch);
    transform.scale = {slasher.homeScale.x * shape.x, slasher.homeScale.y * shape.y, slasher.homeScale.z * shape.z};
    (void)object.SetWorldTransform(transform);
}

TutorialSlashRules::WindupShape ShapeOf(const TutorialSlasher& slasher) {
    TutorialSlashRules::WindupShape shape{};
    shape.turns = slasher.windupTurns;
    shape.counterTurns = slasher.counterTurns;
    shape.anticipateShare = slasher.anticipateShare;
    shape.tiltDegrees = slasher.windupTiltDegrees;
    shape.squash = slasher.squash;
    shape.stretch = slasher.stretch;
    return shape;
}

// 動きを止めて元の向き・大きさに戻す。
void StopMotion(HIKARI::ObjectView object, TutorialSlasher& slasher) {
    if (slasher.windupTime < 0.0f && slasher.recoverTime < 0.0f)
        return;
    slasher.windupTime = -1.0f;
    slasher.recoverTime = -1.0f;
    SetPose(object, slasher, {});
}

// 撃った後：伸びた所から弾みながら元の大きさへ戻る。
void StepRecover(HIKARI::ObjectView object, TutorialSlasher& slasher, float dt) {
    if (slasher.recoverTime < 0.0f)
        return;
    slasher.recoverTime += dt;
    if (slasher.recoverTime >= slasher.recoverSeconds) {
        StopMotion(object, slasher);
        return;
    }
    SetPose(object, slasher,
            TutorialSlashRules::RecoverPose(slasher.recoverTime, slasher.recoverSeconds, slasher.recoverBounces,
                                            slasher.stretch));
}

// 間を置いて動き始め（溜め→大回転）、回り終わった時に斬撃を出して弾んで戻る。撃たなくなったら、動いている途中でも
// 元の向き・大きさに戻す。
void StepFiring(HIKARI::ObjectView object, TutorialSlasher& slasher, Vec3 root, const Scene& scene, float dt,
                uint64_t tick) {
    if (slasher.firing && !slasher.wasFiring)
        slasher.cooldown = slasher.firstDelay;
    slasher.wasFiring = slasher.firing;
    const float distance = std::hypot(scene.playerPosition.x - root.x, scene.playerPosition.z - root.z);
    const bool near = scene.player != nullptr && PlayerRules::IsAlive(*scene.player) &&
                      distance >= slasher.minPlayerDistance && distance <= slasher.maxPlayerDistance;
    if (!slasher.firing) {
        StopMotion(object, slasher);
        return;
    }
    StepRecover(object, slasher, dt);
    if (slasher.windupTime < 0.0f) {
        if (!near)
            return;
        slasher.cooldown -= dt;
        if (slasher.cooldown > 0.0f || !HasFreeSlot(slasher))
            return;
        slasher.cooldown = slasher.interval;
        slasher.recoverTime = -1.0f;
        slasher.windupTime = 0.0f;
        LogSlash("Windup", slasher, tick);
    }
    slasher.cooldown -= dt;
    slasher.windupTime += dt;
    const float t = slasher.windupSeconds > 0.0f ? Clamp01(slasher.windupTime / slasher.windupSeconds) : 1.0f;
    if (t < 1.0f) {
        SetPose(object, slasher, TutorialSlashRules::WindupPose(t, ShapeOf(slasher)));
        return;
    }
    slasher.windupTime = -1.0f;
    slasher.recoverTime = 0.0f;
    SetPose(object, slasher,
            TutorialSlashRules::RecoverPose(0.0f, slasher.recoverSeconds, slasher.recoverBounces, slasher.stretch));
    Spawn(slasher, root, scene, tick);
}

void StepSlasher(HIKARI::ObjectView object, TutorialSlasher& slasher, const HIKARI::GameProjectTransform& transform,
                 const Scene& scene, const HIKARI::FrameContext& frame) {
    if (!slasher.homeSet) {
        slasher.homeRotation = transform.rotation;
        slasher.homeScale = transform.scale;
        slasher.homeSet = true;
    }
    StepFiring(object, slasher, transform.position, scene, frame.fixedDt, frame.fixedTickIndex);
    for (TutorialSlash& slash : slasher.slashes)
        StepSlash(slasher, slash, scene, frame.fixedDt, frame.fixedTickIndex);
}

// カカシの黒い煙：足元（物体の原点）に置いて出し続ける。プレイヤーが遠い間は止めて流体域の枠を空ける。
void ShowSmoke(HIKARI::WorldView& world, HIKARI::ObjectView object, TutorialSlasher& slasher, const Scene& scene) {
    HIKARI::GameProjectTransform transform{};
    const bool wanted = slasher.bodySmoke.IsSet() && scene.player != nullptr && object.GetWorldTransform(transform) &&
                        std::hypot(scene.playerPosition.x - transform.position.x,
                                   scene.playerPosition.z - transform.position.z) <= slasher.bodySmokeRange;
    if (!wanted) {
        if (slasher.smokeHandle.IsValid())
            (void)world.GetVfx().Stop(slasher.smokeHandle);
        slasher.smokeHandle = {};
        return;
    }
    if (slasher.smokeHandle.IsValid() && !world.GetVfx().IsActive(slasher.smokeHandle))
        slasher.smokeHandle = {};
    HIKARI::GameProjectTransform placed{};
    placed.position = transform.position;
    placed.rotation = slasher.homeRotation;
    HIKARI::GameProjectVfxParameterOverrides parameters{};
    VfxParameters::SetFloat(parameters, kAmountInput, slasher.bodySmokeAmount);
    VfxParameters::SetFloat(parameters, kArmsInput, slasher.bodySmokeAmount);
    VfxParameters::SetFloat(parameters, kHeatInput, slasher.bodySmokeHeat);
    VfxParameters::SetFloat(parameters, kBurnInput, 0.0f);
    (void)VfxPlayback::PlayOrUpdate(world, slasher.smokeHandle, slasher.bodySmoke, placed, parameters);
}

// 刃の芯の線は飛ぶ向きを軸にカメラへ向く帯なので、正面から見ると白い筋になる。正面に近いほど薄くする。
float Face(HIKARI::WorldView& world, const TutorialSlasher& slasher, Vec3 position, Quat rotation) {
    HIKARI::GameProjectCameraPose camera{};
    if (!world.GetCamera().GetRenderedPose(camera))
        return 1.0f;
    const Vec3 view = Difference(position, camera.eye);
    if (Length(view) < 0.001f)
        return 1.0f;
    const Vec3 axis = Rotate(rotation, {1.0f, 0.0f, 0.0f});
    const float angle = std::atan2(Length(Cross(view, axis)), std::fabs(Dot(view, axis))) / kRadiansPerDegree;
    return TutorialSlashRules::EdgeOnFace(angle, slasher.edgeOnHideDegrees, slasher.edgeOnFullDegrees);
}

void StopEffect(HIKARI::WorldView& world, TutorialSlash& slash) {
    if (slash.handle.IsValid())
        (void)world.GetVfx().Stop(slash.handle);
    slash.handle = {};
}

// 斬撃のエフェクト：炎の斬撃は炎の刃（空なら煙の斬撃と同じ）。
const HIKARI::VfxAsset& EffectOf(const TutorialSlasher& slasher, const TutorialSlash& slash) {
    return slash.fire && slasher.fireSlashEffect.IsSet() ? slasher.fireSlashEffect : slasher.slashEffect;
}

void ShowSlash(HIKARI::WorldView& world, const TutorialSlasher& slasher, TutorialSlash& slash, float alpha) {
    const HIKARI::VfxAsset& effect = EffectOf(slasher, slash);
    if (slash.phase == Phase::Idle || !effect.IsSet()) {
        StopEffect(world, slash);
        return;
    }
    if (slash.handle.IsValid() && !world.GetVfx().IsActive(slash.handle))
        slash.handle = {};
    // 出すのは飛んでいる間だけ（消えていく途中で出し直さない）。
    if (!slash.handle.IsValid() && slash.phase != Phase::Flying)
        return;
    const Vec3 position = Lerp(slash.previousPosition, slash.position, Clamp01(alpha));
    const Quat rotation = BossMath::BasisRotation(slash.direction, slash.across);
    const float scale = std::max(0.01f, slash.width / std::max(0.01f, slasher.effectWidth));
    HIKARI::GameProjectTransform transform{};
    transform.position = position;
    transform.rotation = rotation;
    transform.scale = {scale * slash.pinch, scale, scale * slash.pinch};
    const float face = Face(world, slasher, position, rotation);
    const bool emitting = slash.phase == Phase::Flying || slash.phase == Phase::Pulled;
    HIKARI::GameProjectVfxParameterOverrides parameters{};
    VfxParameters::SetFloat(parameters, kFlyInput, emitting ? slash.fly : 0.0f);
    VfxParameters::SetFloat(parameters, kImpactInput, slash.impactSeconds > 0.0f ? 1.0f : 0.0f);
    VfxParameters::SetFloat(parameters, kGlowInput, slash.glow * (1.0f + slash.bite));
    VfxParameters::SetColorAlpha(parameters, kFaceInput, {face, face, face}, face);
    if (slash.handle.IsValid()) {
        (void)VfxPlayback::PlayOrUpdate(world, slash.handle, effect, transform, parameters);
        return;
    }
    HIKARI::GameProjectVfxPlayRequest play{};
    play.asset = VfxPlayback::Reference(effect);
    play.transform = transform;
    play.randomSeed = slash.seed;
    play.parameters = parameters;
    slash.handle = world.GetVfx().Play(play);
}

} // namespace

void TutorialSlasherSystem::FixedUpdate(HIKARI::WorldView&, const HIKARI::FrameContext& frame) {
    if (!GameSession::IsPlayingFixed(frame))
        return;
    const Scene scene = FindScene();
    ComponentLookup::ForEachGame<TutorialSlasher>([&](HIKARI::ObjectView object, TutorialSlasher& slasher) {
        HIKARI::GameProjectTransform transform{};
        if (object.GetWorldTransform(transform))
            StepSlasher(object, slasher, transform, scene, frame);
    });
}

void TutorialSlasherSystem::LateUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!GameSession::IsPlaying(frame))
        return;
    const Scene scene = FindScene();
    ComponentLookup::ForEachGame<TutorialSlasher>([&](HIKARI::ObjectView object, TutorialSlasher& slasher) {
        ShowSmoke(world, object, slasher, scene);
        for (TutorialSlash& slash : slasher.slashes)
            ShowSlash(world, slasher, slash, frame.fixedInterpolationAlpha);
    });
}

} // namespace Project_TD2_2
