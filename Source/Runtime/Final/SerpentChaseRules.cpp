#include "SerpentChaseRules.h"

#include <algorithm>
#include <cmath>

#include "HIKARI/Extend/World.h"
#include "../Common/ComponentLookup.h"
#include "../Common/GameLog.h"
#include "../Common/VectorMath.h"
#include "../Gourd/GourdRules.h"
#include "../Mount/CloudMountSystem.h"
#include "../Player/PlayerRules.h"
#include "SerpentAttacks.h"
#include "SerpentMotion.h"

namespace Project_TD2_2::SerpentChaseRules {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;

// 外からの制限を入れる tick の数（入れた tick と、使う側の次の tick に届く）。
constexpr int kLimitTicks = 2;
// 測った速度がこれより速ければ、瞬間移動として前の速度のまま (m/秒)。
constexpr float kTeleportSpeed = 300.0f;
// 霧が尽きたと見る量。
constexpr float kEmptySmoke = 1e-3f;

void LogSmoke(const char* what, uint64_t tick, const SerpentSmokeRuntime& smoke, float level) {
    GameLog::InfoBounded<200>("Serpent", "Smoke%s tick=%llu smoke=%.3f emptySeconds=%.3f drained=%.3f", what,
                              static_cast<unsigned long long>(tick), static_cast<double>(level),
                              static_cast<double>(smoke.emptySeconds), smoke.drained);
}

// 乗っている間、霧を使う（ブーストの分を足す）。足りなければ残りを全部使う。
void Drain(Serpent& serpent, SerpentPlayerView& view, float dt) {
    if (view.gourd == nullptr || !view.riding)
        return;
    Gourd& gourd = *view.gourd;
    const float rate = serpent.chaseSmokePerSecond + (view.boosting ? serpent.chaseBoostSmokePerSecond : 0.0f);
    const float amount = std::max(0.0f, rate) * dt;
    if (amount <= 0.0f)
        return;
    const float before = GourdRules::GetSmoke(gourd);
    if (!GourdRules::TryConsumeSmoke(gourd, amount))
        GourdRules::TryConsumeSmoke(gourd, before);
    serpent.smoke.drained += static_cast<double>(before - GourdRules::GetSmoke(gourd));
}

// 霧が尽きた後：猶予の間は雲を遅くして沈め、吸って戻れば元へ。猶予が切れたら雲を降ろす（落ちて負け）。
void StepEmpty(HIKARI::WorldView& world, Serpent& serpent, SerpentPlayerView& view, float dt, uint64_t tick) {
    SerpentSmokeRuntime& smoke = serpent.smoke;
    const float level = view.gourd != nullptr ? GourdRules::GetSmoke(*view.gourd) : 0.0f;
    const bool empty = view.gourd != nullptr && view.riding && level <= kEmptySmoke;
    if (!empty) {
        // 吸って戻った（Back）か、雲から降りた（Gone）。
        if (smoke.empty)
            LogSmoke(view.riding ? "Back" : "Gone", tick, smoke, level);
        smoke.empty = false;
        smoke.emptySeconds = 0.0f;
        smoke.forcedDown = false;
        return;
    }
    if (!smoke.empty) {
        smoke.empty = true;
        smoke.emptySeconds = 0.0f;
        LogSmoke("Empty", tick, smoke, level);
    }
    smoke.emptySeconds += dt;
    if (smoke.forcedDown || smoke.emptySeconds < serpent.chaseEmptyGraceSeconds)
        return;
    // 降ろすのは 1 度だけ（解除の間もまだ乗っているので、降り終わるまで試し直さない）。
    smoke.forcedDown = true;
    const bool down = CloudMountSystem::ScriptDismount(world, view.object, "smoke", tick);
    LogSmoke(down ? "Out" : "OutRefused", tick, smoke, level);
}

// 筋斗雲とひょうたんへ、この tick の制限を入れる（入れ直さなければ切れる）。
void ApplyLimits(Serpent& serpent, SerpentPlayerView& view, float dt) {
    SerpentAttackRuntime& attack = serpent.attack;
    attack.slowLeft = std::max(0.0f, attack.slowLeft - dt);
    if (attack.slowLeft <= 0.0f)
        attack.slowScale = 1.0f;
    if (view.gourd != nullptr)
        view.gourd->rideAbsorbTicks = kLimitTicks;
    if (view.mount == nullptr)
        return;
    const float level = view.gourd != nullptr ? GourdRules::GetSmoke(*view.gourd) : 0.0f;
    const bool lacking = view.gourd != nullptr && level < serpent.chaseMinSmokeToSummon;
    CloudMountExternal external;
    external.speedScale = attack.slowScale;
    if (serpent.smoke.empty) {
        external.speedScale = std::min(external.speedScale, serpent.chaseEmptySpeedScale);
        external.sinkSpeed = serpent.chaseEmptySinkSpeed;
    }
    external.blockSummon = lacking;
    external.blockCatch = lacking;
    external.ticks = kLimitTicks;
    view.mount->external = external;
}

} // namespace

SerpentPlayerView CollectPlayer(HIKARI::WorldView& world, Serpent& serpent, float dt) {
    (void)world;
    SerpentPlayerView view;
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView object, Player& player) {
        HIKARI::GameProjectTransform transform{};
        if (view.player != nullptr || !object.GetWorldTransform(transform))
            return;
        view.object = object.GetHandle();
        view.player = &player;
        view.mount = ComponentLookup::GameOnObject<CloudMount>(object);
        view.center = transform.position;
        view.riding = PlayerRules::IsRiding(player);
        view.boosting = view.mount != nullptr && view.mount->flight.boosting;
    });
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView, Gourd& gourd) {
        if (view.gourd == nullptr && view.player != nullptr &&
            HIKARI::Extend::ObjectOf(gourd.player).GetHandle().value == view.object.value)
            view.gourd = &gourd;
    });
    SerpentChaseRuntime& chase = serpent.chase;
    // dt が 0（段階の切り替えの中で見るだけ）の時は、測った速度も前の位置も変えない。
    if (dt <= 0.0f) {
        view.velocity = chase.playerVelocity;
        return view;
    }
    if (view.player == nullptr) {
        chase.lastPlayerKnown = false;
        return view;
    }
    if (chase.lastPlayerKnown) {
        const Vec3 velocity = VectorMath::Scale(VectorMath::Difference(view.center, chase.lastPlayer), 1.0f / dt);
        if (VectorMath::Length(velocity) <= kTeleportSpeed)
            chase.playerVelocity = velocity;
    }
    chase.lastPlayer = view.center;
    chase.lastPlayerKnown = true;
    view.velocity = chase.playerVelocity;
    return view;
}

void Begin(Serpent& serpent, const SerpentPlayerView& view) {
    // プレイヤーの速度の測り始めは残す（輪を作り直しても、前の tick の位置は使える）。
    const Vec3 lastPlayer = serpent.chase.lastPlayer;
    const bool lastKnown = serpent.chase.lastPlayerKnown;
    const Vec3 playerVelocity = serpent.chase.playerVelocity;
    SerpentMotion::BeginChase(serpent, view.center, view.player != nullptr);
    serpent.chase.lastPlayer = lastPlayer;
    serpent.chase.lastPlayerKnown = lastKnown;
    serpent.chase.playerVelocity = playerVelocity;
    SerpentAttacks::Reset(serpent);
    serpent.smoke = {};
}

void Step(HIKARI::WorldView& world, Serpent& serpent, SerpentPlayerView& view, float dt, uint64_t tick) {
    const SerpentState& state = serpent.state;
    // プレイヤーがいなければ、頭の前の保つ距離の所を追う相手にする（下限の速さで輪を回る）。
    const Vec3 player =
        view.player != nullptr
            ? view.center
            : VectorMath::Add(state.headPosition, VectorMath::Scale(state.headForward, serpent.chaseLeadDistance));
    SerpentMotion::StepChase(serpent, player, view.player != nullptr ? view.velocity : Vec3{}, dt, tick);
    Drain(serpent, view, dt);
    StepEmpty(world, serpent, view, dt, tick);
    SerpentAttacks::Step(serpent, view, dt, tick);
    ApplyLimits(serpent, view, dt);
}

} // namespace Project_TD2_2::SerpentChaseRules
