#include "TutorialTargetSystem.h"

#include <string_view>

#include "HIKARI/Extend/World.h"
#include "../Combat/Damageable.h"
#include "../Common/ComponentLookup.h"
#include "../Common/GameLog.h"
#include "../Common/GameSession.h"
#include "../Player/Player.h"
#include "../Player/PlayerRules.h"
#include "TutorialTarget.h"
#include "TutorialTargetRules.h"

namespace Project_TD2_2 {
namespace {

struct PlayerRef {
    HIKARI::ObjectView object{};
    Player* player = nullptr;
    HIKARI::GameProjectFloat3 position{};
};

PlayerRef FindPlayer() {
    PlayerRef found{};
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView object, Player& player) {
        HIKARI::GameProjectTransform transform{};
        if (found.player == nullptr && object.GetWorldTransform(transform)) {
            found.object = object;
            found.player = &player;
            found.position = transform.position;
        }
    });
    return found;
}

void LogTarget(const char* what, HIKARI::ObjectView object, const TutorialTarget& target, uint64_t tick) {
    const std::string_view name = object.GetName();
    GameLog::InfoBounded<160>("Tutorial", "Target%s %.*s hits=%d tick=%llu fireHits=%d", what,
                              static_cast<int>(name.size()), name.data(), target.hits,
                              static_cast<unsigned long long>(tick), target.fireHits);
}

// 当たった数を数え、減った HP を満たし、当てた側から見て奥へ揺らし始める。
void CountHits(HIKARI::ObjectView object, TutorialTarget& target, const PlayerRef& player,
               HIKARI::GameProjectFloat3 position, uint64_t tick) {
    Damageable* damageable = ComponentLookup::GameOnObject<Damageable>(object);
    if (damageable == nullptr)
        return;
    if (!target.started) {
        target.seenHitCount = damageable->hitCount;
        target.seenFireHitCount = damageable->fireHitCount;
        return;
    }
    if (damageable->hitCount != target.seenHitCount) {
        target.hits += static_cast<int>(damageable->hitCount - target.seenHitCount);
        target.seenHitCount = damageable->hitCount;
        target.fireHits += static_cast<int>(damageable->fireHitCount - target.seenFireHitCount);
        target.seenFireHitCount = damageable->fireHitCount;
        const HIKARI::GameProjectFloat3 from = player.player != nullptr ? player.position : position;
        const HIKARI::GameProjectFloat3 axis =
            TutorialTargetRules::WobbleAxis(from, position, HIKARI::GameProjectFloat3{1.0f, 0.0f, 0.0f});
        target.wobbleAxis = {axis.x, axis.y, axis.z};
        target.wobbleTime = 0.0f;
        LogTarget("Hit", object, target, tick);
    }
    // 壊れない的：半分を切ったら満たす（0 になると弾を受け付けなくなる）。
    if (damageable->Health() < 0.5f * damageable->maxHealth)
        damageable->Refill(damageable->maxHealth);
}

void StepWobble(HIKARI::ObjectView object, TutorialTarget& target, float dt) {
    if (target.wobbleTime < 0.0f)
        return;
    target.wobbleTime += dt;
    HIKARI::GameProjectTransform transform{};
    if (!object.GetWorldTransform(transform))
        return;
    const bool settled =
        TutorialTargetRules::WobbleSettled(target.wobbleTime, target.wobbleDegrees, target.wobbleDamping);
    const float angle = settled ? 0.0f
                                : TutorialTargetRules::WobbleAngle(target.wobbleTime, target.wobbleDegrees,
                                                                   target.wobbleFrequency, target.wobbleDamping);
    const HIKARI::GameProjectFloat3 axis{target.wobbleAxis.x, target.wobbleAxis.y, target.wobbleAxis.z};
    transform.rotation = TutorialTargetRules::Tilted(target.homeRotation, axis, angle);
    (void)object.SetWorldTransform(transform);
    if (settled)
        target.wobbleTime = -1.0f;
}

// プレイヤーが近い間は、ロックオンと照準の相手をこの的にする。離れたら、この的へのロックを外す。
void ProvideLock(HIKARI::ObjectView object, TutorialTarget& target, PlayerRef& player,
                 HIKARI::GameProjectFloat3 position, uint64_t tick) {
    if (player.player == nullptr)
        return;
    Player& p = *player.player;
    const HIKARI::GameProjectObjectHandle self = object.GetHandle();
    const bool wasActive = target.active;
    target.active = PlayerRules::IsAlive(p) &&
                    TutorialTargetRules::HorizontalDistance(player.position, position) <= target.activeRange;
    const bool lockedHere = PlayerRules::GetLockTarget(p).value == self.value;
    if (!target.active) {
        if (wasActive && lockedHere)
            PlayerRules::ReleaseLock(p);
        return;
    }
    PlayerRules::SetLockCandidates(p, &self, 1);
    if (p.lockedOn && !lockedHere) {
        PlayerRules::SetLockTarget(p, self);
        LogTarget("Lock", object, target, tick);
    }
    if (PlayerRules::GetLockTarget(p).value == self.value)
        PlayerRules::SetLockTargetShape(p, target.lockHalfHeight);
}

} // namespace

void TutorialTargetSystem::FixedUpdate(HIKARI::WorldView&, const HIKARI::FrameContext& frame) {
    if (!GameSession::IsPlayingFixed(frame))
        return;
    PlayerRef player = FindPlayer();
    ComponentLookup::ForEachGame<TutorialTarget>([&](HIKARI::ObjectView object, TutorialTarget& target) {
        HIKARI::GameProjectTransform transform{};
        if (!object.GetWorldTransform(transform))
            return;
        if (!target.started)
            target.homeRotation = transform.rotation;
        CountHits(object, target, player, transform.position, frame.fixedTickIndex);
        target.started = true;
        StepWobble(object, target, frame.fixedDt);
        ProvideLock(object, target, player, transform.position, frame.fixedTickIndex);
    });
}

void TutorialTargetSystem::LateUpdate(HIKARI::WorldView&, const HIKARI::FrameContext& frame) {
    if (!GameSession::IsPlaying(frame))
        return;
    PlayerRef player = FindPlayer();
    if (player.player == nullptr)
        return;
    ComponentLookup::ForEachGame<TutorialTarget>([&](HIKARI::ObjectView object, TutorialTarget& target) {
        if (target.active && PlayerRules::GetLockTarget(*player.player).value == object.GetHandle().value)
            PlayerRules::SetLockTargetShape(*player.player, target.lockHalfHeight);
    });
}

} // namespace Project_TD2_2
