#include "TutorialFlowSystem.h"

#include <algorithm>

#include "HIKARI/Extend/World.h"
#include "../Common/ComponentLookup.h"
#include "../Common/GameLog.h"
#include "../Common/GameSession.h"
#include "../Gourd/GourdComponent.h"
#include "../Player/Player.h"
#include "../Player/PlayerRules.h"
#include "../Stage/StageBarrier.h"
#include "TutorialFlow.h"
#include "TutorialFlowRules.h"
#include "TutorialTarget.h"

namespace Project_TD2_2 {
namespace {

using namespace TutorialFlowRules;

struct PlayerRef {
    Player* player = nullptr;
    HIKARI::GameProjectFloat3 position{};
};

PlayerRef FindPlayer() {
    PlayerRef found{};
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView object, Player& player) {
        HIKARI::GameProjectTransform transform{};
        if (found.player == nullptr && object.GetWorldTransform(transform)) {
            found.player = &player;
            found.position = transform.position;
        }
    });
    return found;
}

bool IsAbsorbing() {
    bool absorbing = false;
    ComponentLookup::ForEachGame<Gourd>(
        [&](HIKARI::ObjectView, Gourd& gourd) { absorbing = absorbing || gourd.absorbing; });
    return absorbing;
}

int TargetHits(const TutorialFlow& flow) {
    const TutorialTarget* target = flow.target.Get<TutorialTarget>();
    return target != nullptr ? target->hits : 0;
}

bool LockedOnTarget(const TutorialFlow& flow, const Player& player) {
    if (!player.lockedOn || !flow.target.IsAlive())
        return false;
    return PlayerRules::GetLockTarget(player).value == HIKARI::Extend::HandleOf(flow.target).value;
}

void LogStep(const char* what, const TutorialFlow& flow, uint64_t tick) {
    GameLog::InfoBounded<160>("Tutorial", "%s step=%d tick=%llu", what, flow.step + 1,
                              static_cast<unsigned long long>(tick));
}

void Remember(TutorialFlow& flow, const PlayerRef& player) {
    flow.lastPosition = player.position;
    flow.lastForward = player.player->moveForward;
    flow.lastState = player.player->state;
    flow.seenHits = TargetHits(flow);
}

// いまの課題の量を、前の tick からの差で足す。
void Measure(TutorialFlow& flow, const PlayerRef& ref, float dt) {
    const Player& player = *ref.player;
    const bool entered = player.state != flow.lastState;
    switch (flow.step) {
    case kStepWalk:
        if (player.state == PlayerState::Normal)
            flow.goalA += WalkedDistance(flow.lastPosition, ref.position, flow.moveTeleportMeters);
        flow.goalB += TurnedDegrees(flow.lastForward, player.moveForward);
        break;
    case kStepLock:
        if (LockedOnTarget(flow, player))
            flow.goalA = 1.0f;
        break;
    case kStepGourd:
        flow.goalA += static_cast<float>(std::max(0, TargetHits(flow) - flow.seenHits));
        if (IsAbsorbing())
            flow.goalB += dt;
        break;
    case kStepRoll:
        if (entered && player.state == PlayerState::Roll)
            flow.goalA += 1.0f;
        break;
    case kStepHeal:
        if (player.state == PlayerState::Heal)
            flow.healSeen = true;
        else if (flow.healSeen)
            flow.goalA = 1.0f;
        break;
    default: break;
    }
}

void OpenGate(const TutorialFlow& flow) {
    if (StageBarrier* barrier = flow.gate.Get<StageBarrier>())
        barrier->closed = false;
}

// 課題が始まる時の支度（回復の課題は HP を減らしておく）。
void BeginStep(TutorialFlow& flow, Player& player, uint64_t tick) {
    flow.goalA = 0.0f;
    flow.goalB = 0.0f;
    flow.stepTime = 0.0f;
    flow.clearTime = -1.0f;
    flow.healSeen = false;
    if (flow.step >= kStepCount) {
        flow.doneTime = 0.0f;
        OpenGate(flow);
        LogStep("Done", flow, tick);
        return;
    }
    if (flow.step == kStepHeal) {
        const float damage =
            DamageToShare(PlayerRules::GetHealth(player), PlayerRules::GetMaxHealth(player), flow.healHealthShare);
        if (damage > 0.0f)
            (void)PlayerRules::ApplyDamageOverTime(player, damage);
    }
    LogStep("Step", flow, tick);
}

// 課題ができた時の後始末（回復の課題の後は、HP と回復の回数を満たす）。
void FinishStep(TutorialFlow& flow, Player& player, uint64_t tick) {
    flow.clearTime = 0.0f;
    if (flow.step == kStepHeal && flow.restoreAfterHeal && PlayerRules::IsAlive(player)) {
        player.health = player.maxHealth;
        player.healCharges = player.maxHealCharges;
    }
    LogStep("Clear", flow, tick);
}

void Step(TutorialFlow& flow, const PlayerRef& ref, const HIKARI::FrameContext& frame) {
    Player& player = *ref.player;
    const float dt = frame.fixedDt;
    if (!flow.started) {
        flow.started = true;
        Remember(flow, ref);
        BeginStep(flow, player, frame.fixedTickIndex);
        return;
    }
    if (flow.step >= kStepCount) {
        flow.doneTime += dt;
        return;
    }
    flow.stepTime += dt;
    if (flow.clearTime >= 0.0f) {
        flow.clearTime += dt;
        if (flow.clearTime >= flow.clearSeconds) {
            ++flow.step;
            BeginStep(flow, player, frame.fixedTickIndex);
        }
        Remember(flow, ref);
        return;
    }
    Measure(flow, ref, dt);
    Remember(flow, ref);
    if (StepDone(flow))
        FinishStep(flow, player, frame.fixedTickIndex);
}

} // namespace

void TutorialFlowSystem::FixedUpdate(HIKARI::WorldView&, const HIKARI::FrameContext& frame) {
    if (!GameSession::IsPlayingFixed(frame))
        return;
    const PlayerRef player = FindPlayer();
    if (player.player == nullptr || !player.player->initialized)
        return;
    ComponentLookup::ForEachGame<TutorialFlow>(
        [&](HIKARI::ObjectView, TutorialFlow& flow) { Step(flow, player, frame); });
}

} // namespace Project_TD2_2
