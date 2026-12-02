#include "BurnFieldSystem.h"

#include <algorithm>

#include "../Common/ComponentLookup.h"
#include "../Common/GameLog.h"
#include "../Common/GameSession.h"
#include "../Common/TraceInterval.h"
#include "../Common/VectorMath.h"
#include "../Gourd/GourdRules.h"
#include "../Player/PlayerRules.h"
#include "BurnFieldComponent.h"
#include "BurnFieldLookup.h"
#include "BurnFieldVisuals.h"

namespace Project_TD2_2 {
namespace {

using VectorMath::kRadiansPerDegree;
// 1/60 秒を足し続けた時の丸め誤差で、手傷の始まりが 1 tick 遅れないための余裕 (秒)。
constexpr float kContactSlack = 1e-4f;

struct PlayerOnField {
    bool found = false;
    HIKARI::GameProjectFloat3 position{};
    HIKARI::GameProjectFloat3 facing{0.0f, 0.0f, 1.0f};
    // この FixedUpdate の中だけ使う（次の tick へ持ち越さない）。
    Player* component = nullptr;
};

// 同じ炎上でも、火の上にいる間だけ地面のダメージ率を使う。HP の更新は PlayerSystem が行う。
PlayerOnField StepFire(BurnField& field, float dt, uint64_t tick) {
    PlayerOnField seen;
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView object, Player& player) {
        HIKARI::GameProjectTransform transform{};
        if (seen.found || !object.GetWorldTransform(transform))
            return;
        seen.found = true;
        seen.position = transform.position;
        seen.facing = PlayerRules::GetFacing(player);
        seen.component = &player;
        field.fireDamageTotal = PlayerRules::GetBurnDamageTotal(player);
        // 無敵中は接触時間を数えない。ローリングで抜ける間は燃え移らない。
        // 床から fireReachHeight より高い所（筋斗雲で飛んでいる時など）は触れていない。
        if (!PlayerRules::IsAlive(player) || PlayerRules::IsInvulnerable(player) ||
            transform.position.y - field.map.FloorY() > field.fireReachHeight ||
            !field.map.AnyBurningWithin(transform.position, field.contactRadius)) {
            field.contactSeconds = 0.0f;
            return;
        }
        field.contactSeconds += dt;
        if (field.contactSeconds + kContactSlack < field.damageDelay)
            return;
        PlayerRules::Ignite(player, PlayerBurnCause::Ground, tick);
        PlayerRules::SetGroundFire(player, field.damagePerSecond);
    });
    if (!seen.found)
        field.contactSeconds = 0.0f;
    return seen;
}

// 吸い込み中は近くの火から消し、消した面積を煙と火弾の残りへ反映する。
void StepAbsorb(BurnField& field, const PlayerOnField& player, float dt, uint64_t tick) {
    bool handled = false;
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView, Gourd& gourd) {
        if (handled)
            return;
        handled = true;
        if (!player.found || !GourdRules::CanTakeIn(gourd)) {
            field.absorbBudget = 0.0f;
            return;
        }
        if (PlayerRules::IsPlayerOnFire(*player.component)) {
            PlayerRules::Extinguish(*player.component, PlayerBurnEnd::Absorb, tick);
            field.contactSeconds = 0.0f;
        }
        const float rate = std::max(0.0f, field.absorbAreaPerSecond) * dt;
        // 1 tick の量が 1 セルに満たなくても、ためて丸ごと消す。吸う相手が無い間にためすぎない。
        field.absorbBudget = std::min(field.absorbBudget + rate, field.map.CellArea() + rate);
        const float perArea = std::max(0.0f, field.smokePerArea);
        const float cleared =
            field.map.ClearFan(player.position, player.facing, field.absorbRange,
                               field.absorbFanDegrees * kRadiansPerDegree, field.absorbNear, field.absorbBudget);
        if (cleared <= 0.0f)
            return;
        field.absorbBudget = std::max(0.0f, field.absorbBudget - cleared);
        field.absorbedAreaTotal += static_cast<double>(cleared);
        field.smokeGivenTotal += static_cast<double>(GourdRules::AddSmoke(gourd, cleared * perArea));
        // 火を吸った：消した面積だけ火弾へ近づける（入りきらずに捨てた煙の分も、消した火は数える）。
        GourdRules::AddAbsorbedFireArea(gourd, cleared);
    });
    if (!handled)
        field.absorbBudget = 0.0f;
}

void Trace(const BurnField& field) {
    if (!TraceInterval::Due(field.traceEveryFrames, field.tick))
        return;
    GameLog::InfoBounded<576>(
        "Burn",
        "Trace tick=%llu cells=%zu area=%.3f contact=%.3f fireDamage=%.3f absorbedArea=%.3f smokeGiven=%.3f "
        "emitters=%d tiles=%d stride=%d flamesFull=%d flamesLite=%d fuelLength=%.2f fuelWidth=%.2f fluidAccepted=%d "
        "maxGap=%d blasts=%u",
        static_cast<unsigned long long>(field.tick), field.map.BurningCells(),
        static_cast<double>(field.map.BurningArea()), static_cast<double>(field.contactSeconds), field.fireDamageTotal,
        field.absorbedAreaTotal, field.smokeGivenTotal, field.activeEmitters, field.burningTiles, field.emitterStride,
        field.fullTileFlames, field.liteTileFlames, static_cast<double>(field.traceAlong),
        static_cast<double>(field.traceAcross), static_cast<int>(field.fluidAccepted), field.maxFeedGap,
        field.blastCount);
}

// 描画フレームの、プレイヤーの体の炎の様子（プレイヤーは 1 人）。
BurnBody SeeBody() {
    BurnBody body;
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView object, Player& player) {
        HIKARI::GameProjectTransform transform{};
        if (body.found || !object.GetWorldTransform(transform))
            return;
        body.found = true;
        body.position = transform.position;
        body.remaining = PlayerRules::GetBurnRemaining(player);
        body.endings = PlayerRules::GetBurnEndings(player);
        const PlayerBurnEnd reason = PlayerRules::GetBurnEndReason(player);
        body.scatter = reason == PlayerBurnEnd::Roll || reason == PlayerBurnEnd::Absorb;
    });
    return body;
}

} // namespace

namespace BurnFieldSystem {

void FixedUpdate(HIKARI::WorldView&, const HIKARI::FrameContext& frame) {
    if (!GameSession::IsPlayingFixed(frame))
        return;
    BurnFieldLookup::FirstReadyField(BurnFieldLookup::Initialize::IfNeeded, [&](HIKARI::ObjectView, BurnField& field) {
        ++field.tick;
        field.map.Step(frame.fixedDt);
        const PlayerOnField player = StepFire(field, frame.fixedDt, frame.fixedTickIndex);
        StepAbsorb(field, player, frame.fixedDt, frame.fixedTickIndex);
        Trace(field);
    });
}

void PreRender(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    BurnFieldLookup::FirstReadyField(BurnFieldLookup::Initialize::Skip,
                                     [&](HIKARI::ObjectView object, BurnField& field) {
                                         BurnFieldVisuals::Render(world, object, field, SeeBody(), frame.gameDt);
                                     });
}

} // namespace BurnFieldSystem
} // namespace Project_TD2_2
