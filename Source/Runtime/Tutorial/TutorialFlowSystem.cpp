#include "TutorialFlowSystem.h"

#include <algorithm>
#include <cmath>
#include <string_view>

#include "HIKARI/Extend/World.h"
#include "../Common/ComponentLookup.h"
#include "../Common/GameLog.h"
#include "../Common/GameSession.h"
#include "../Common/SessionMemory.h"
#include "../Common/VfxParameters.h"
#include "../Common/VfxPlayback.h"
#include "../Gourd/GourdComponent.h"
#include "../Gourd/GourdRules.h"
#include "../Opening/OpeningRules.h"
#include "../Player/Player.h"
#include "../Player/PlayerRules.h"
#include "../Stage/StageBarrier.h"
#include "../Stage/StageCrossing.h"
#include "TutorialFlow.h"
#include "TutorialFlowRules.h"
#include "TutorialSlasher.h"
#include "TutorialTarget.h"

namespace Project_TD2_2 {
namespace {

using namespace TutorialFlowRules;

// 土の煙を吸う課題の始めに、ひょうたんの空きを、溜める量のこの倍は作っておく（満杯だと吸っても増えない）。
constexpr float kAbsorbRoomScale = 1.5f;
// やり直しで終わった所から始める時の「終わってからの秒」（終わりの文を出し終えた後にしておく）。
constexpr float kSkippedDoneTime = 1.0e6f;

struct PlayerRef {
    Player* player = nullptr;
    HIKARI::GameProjectFloat3 position{};
    Gourd* gourd = nullptr;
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
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView, Gourd& gourd) {
        if (found.gourd == nullptr)
            found.gourd = &gourd;
    });
    return found;
}

int TargetHits(const TutorialFlow& flow) {
    const TutorialTarget* target = flow.target.Get<TutorialTarget>();
    return target != nullptr ? target->hits : 0;
}

int TargetFireHits(const TutorialFlow& flow) {
    const TutorialTarget* target = flow.target.Get<TutorialTarget>();
    return target != nullptr ? target->fireHits : 0;
}

TutorialSlasher* Slasher(const TutorialFlow& flow) { return flow.target.Get<TutorialSlasher>(); }

float Smoke(const PlayerRef& ref) { return ref.gourd != nullptr ? GourdRules::GetSmoke(*ref.gourd) : 0.0f; }

bool FireShotActive(const PlayerRef& ref) { return ref.gourd != nullptr && GourdRules::IsFireShot(*ref.gourd); }

bool LockedOnTarget(const TutorialFlow& flow, const Player& player) {
    if (!player.lockedOn || !flow.target.IsAlive())
        return false;
    return PlayerRules::GetLockTarget(player).value == HIKARI::Extend::HandleOf(flow.target).value;
}

void LogStep(const char* what, const TutorialFlow& flow, uint64_t tick) {
    GameLog::InfoBounded<160>("Tutorial", "%s step=%d tick=%llu", what, flow.step + 1,
                              static_cast<unsigned long long>(tick));
}

void Remember(TutorialFlow& flow, const PlayerRef& ref) {
    flow.lastPosition = ref.position;
    flow.lastForward = ref.player->moveForward;
    flow.lastState = ref.player->state;
    flow.seenHits = TargetHits(flow);
    flow.seenFireHits = TargetFireHits(flow);
    flow.lastSmoke = Smoke(ref);
    if (const TutorialSlasher* slasher = Slasher(flow)) {
        flow.seenDodged = slasher->dodged;
        flow.seenCaught = slasher->caught;
        flow.seenFireCaught = slasher->fireCaught;
    }
}

// 火を吸う課題：炎の斬撃を吸い取ったら目標 0、火弾が的に当たったら目標 1。吸った後、火弾が切れたまま
// fireShotGraceSeconds たっても当たらなければ、目標 0 を戻す（吸う行が濃く戻り、カカシがまた撃つ）。
void MeasureFire(TutorialFlow& flow, const PlayerRef& ref, const TutorialSlasher* slasher, float dt, uint64_t tick) {
    if (slasher != nullptr && slasher->fireCaught > flow.seenFireCaught)
        flow.goalA = 1.0f;
    flow.goalB += static_cast<float>(std::max(0, TargetFireHits(flow) - flow.seenFireHits));
    if (GoalFraction(flow, 1) >= 1.0f) {
        // 火弾が当たった（火を吸っていた）。
        flow.goalA = 1.0f;
        return;
    }
    if (GoalFraction(flow, 0) < 1.0f || FireShotActive(ref)) {
        flow.fireLapse = 0.0f;
        return;
    }
    flow.fireLapse += dt;
    if (flow.fireLapse < flow.fireShotGraceSeconds)
        return;
    flow.goalA = 0.0f;
    flow.fireLapse = 0.0f;
    LogStep("FireLapse", flow, tick);
}

// いまの課題の量を、前の tick からの差で足す。
void Measure(TutorialFlow& flow, const PlayerRef& ref, float dt, uint64_t tick) {
    const Player& player = *ref.player;
    const TutorialSlasher* slasher = Slasher(flow);
    switch (flow.step) {
    case kStepWalk:
        if (player.state == PlayerState::Normal)
            flow.goalA += WalkedDistance(flow.lastPosition, ref.position, flow.moveTeleportMeters);
        flow.goalB += TurnedDegrees(flow.lastForward, player.moveForward);
        break;
    case kStepDash:
        if (player.sprinting)
            flow.goalA += WalkedDistance(flow.lastPosition, ref.position, flow.moveTeleportMeters);
        break;
    case kStepLock:
        if (LockedOnTarget(flow, player))
            flow.goalA = 1.0f;
        break;
    case kStepShoot: flow.goalA += static_cast<float>(std::max(0, TargetHits(flow) - flow.seenHits)); break;
    case kStepAbsorb: flow.goalA += std::max(0.0f, Smoke(ref) - flow.lastSmoke); break;
    case kStepDodge:
        if (slasher != nullptr)
            flow.goalA += static_cast<float>(std::max(0, slasher->dodged - flow.seenDodged));
        break;
    case kStepSwallow:
        if (slasher != nullptr)
            flow.goalA += static_cast<float>(std::max(0, slasher->caught - flow.seenCaught));
        break;
    case kStepFire: MeasureFire(flow, ref, slasher, dt, tick); break;
    case kStepHeal:
        if (player.state == PlayerState::Heal)
            flow.healSeen = true;
        else if (flow.healSeen)
            flow.goalA = 1.0f;
        break;
    default: break;
    }
}

// 練習の斬撃を撃たせるか：回避と斬撃を吸う課題の間。火を吸う課題では、炎の斬撃を吸っていない（または火弾が切れて
// 吸い直す）間だけ炎の斬撃を撃たせる。回復の課題では、HP が満タン（回復できない）の間だけ撃たせる。
void DriveSlasher(const TutorialFlow& flow, const Player& player) {
    TutorialSlasher* slasher = Slasher(flow);
    if (slasher == nullptr)
        return;
    bool firing = flow.step < kStepCount && flow.clearTime < 0.0f && StepUsesSlashes(flow.step);
    if (firing && flow.step == kStepFire)
        firing = GoalFraction(flow, 0) < 1.0f;
    if (firing && flow.step == kStepHeal)
        firing = !flow.healSeen && PlayerRules::GetHealth(player) >= PlayerRules::GetMaxHealth(player);
    slasher->firing = firing;
    slasher->fireSlashes = flow.step == kStepFire;
}

void OpenGate(const TutorialFlow& flow) {
    if (StageBarrier* barrier = flow.gate.Get<StageBarrier>())
        barrier->closed = false;
}

// 終えたことを Play の覚え書きに残す。やり直しで始める渡りがあれば、渡り終えたことにする（その渡りの戻り場所、
// つまりボスの島から始まる）。
void RememberDone(const TutorialFlow& flow) {
    SessionMemory* memory = CurrentSessionMemory();
    if (memory == nullptr)
        return;
    memory->tutorialDone = true;
    if (!memory->crossedStage.empty() || !flow.restartCrossing.IsAlive())
        return;
    const std::string_view name = HIKARI::Extend::ObjectOf(flow.restartCrossing).GetName();
    memory->crossedStage.assign(name.data(), name.size());
}

// この Play でもうチュートリアルを終えた（または島を渡った）か。やり直しでは課題を出さない。
bool AlreadyDone() {
    const SessionMemory* memory = CurrentSessionMemory();
    return memory != nullptr && (memory->tutorialDone || !memory->crossedStage.empty());
}

// 課題が始まる時の支度（土の煙を吸う課題はひょうたんに空きを作り、回復の課題は回復の回数を 1 は残す）。
void BeginStep(TutorialFlow& flow, const PlayerRef& ref, uint64_t tick) {
    Player& player = *ref.player;
    flow.goalA = 0.0f;
    flow.goalB = 0.0f;
    flow.stepTime = 0.0f;
    flow.clearTime = -1.0f;
    flow.healSeen = false;
    flow.fireLapse = 0.0f;
    if (flow.step >= kStepCount) {
        flow.doneTime = 0.0f;
        OpenGate(flow);
        RememberDone(flow);
        LogStep("Done", flow, tick);
        return;
    }
    if (flow.step == kStepAbsorb && ref.gourd != nullptr) {
        Gourd& gourd = *ref.gourd;
        const float room = flow.absorbSmoke * kAbsorbRoomScale;
        if (GourdRules::GetCapacity(gourd) - GourdRules::GetSmoke(gourd) < room)
            gourd.storedSmoke = std::max(0.0f, GourdRules::GetCapacity(gourd) - room);
    }
    if (flow.step == kStepHeal && player.healCharges <= 0)
        player.healCharges = 1;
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

// デバッグ：残りの課題を全部終えたことにする（回復の課題の後と同じく HP と回復の回数を満たし、壁を開ける）。
void SkipAll(TutorialFlow& flow, Player& player, const PlayerRef& ref, uint64_t tick) {
    LogStep("DebugSkip", flow, tick);
    if (flow.restoreAfterHeal && PlayerRules::IsAlive(player)) {
        player.health = player.maxHealth;
        player.healCharges = player.maxHealCharges;
    }
    flow.step = kStepCount;
    BeginStep(flow, ref, tick);
}

// デバッグで移れる渡り（やり直しの渡りで、まだ渡っていない）。
StageCrossing* WarpCrossing(const TutorialFlow& flow) {
    if (!flow.debugSkipWarp)
        return nullptr;
    StageCrossing* crossing = flow.restartCrossing.Get<StageCrossing>();
    return crossing != nullptr && !crossing->crossed ? crossing : nullptr;
}

// デバッグ：やり直しの渡りを渡り終えたことにして、その戻り場所へ移す。負けた後のやり直しと同じ道を通す
// （覚え書きに渡りの名前を入れ、渡りに「やり直しの確かめ」をもう一度させると、次の固定 tick の StageSystem が
// 後ろの壁を閉じ、霧を濃くしきって、プレイヤーを戻り場所に置く）。
void WarpToRestart(const TutorialFlow& flow, uint64_t tick) {
    StageCrossing* crossing = WarpCrossing(flow);
    SessionMemory* memory = CurrentSessionMemory();
    if (crossing == nullptr || memory == nullptr)
        return;
    const std::string_view name = HIKARI::Extend::ObjectOf(flow.restartCrossing).GetName();
    if (memory->crossedStage.empty())
        memory->crossedStage.assign(name.data(), name.size());
    if (memory->crossedStage != name)
        return;
    crossing->restoreChecked = false;
    LogStep("DebugWarp", flow, tick);
}

// タイトルで「ボス戦から」を選んだ時（覚え書きの頼みを 1 度だけ読んで消す）：やり直しの渡りを渡り終えたことにして、
// その戻り場所（ボスの島の入口）へ移す。デバッグの飛ばしと同じく、次の固定 tick の StageSystem が後ろの壁を閉じ、
// プレイヤーを戻り場所に置く。チュートリアルを終えたことは、タイトルが覚え書きに入れてある。
void TakeBossStart(const TutorialFlow& flow, uint64_t tick) {
    SessionMemory* memory = CurrentSessionMemory();
    if (memory == nullptr || !memory->bossStartPending)
        return;
    memory->bossStartPending = false;
    StageCrossing* crossing = flow.restartCrossing.Get<StageCrossing>();
    if (crossing == nullptr) {
        GameLog::Warn("Tutorial", "[TutorialFlow] ボス戦から始める渡り（restartCrossing）が空です。初めの所から始めます");
        return;
    }
    const std::string_view name = HIKARI::Extend::ObjectOf(flow.restartCrossing).GetName();
    memory->crossedStage.assign(name.data(), name.size());
    crossing->restoreChecked = false;
    LogStep("BossStart", flow, tick);
}

void Step(TutorialFlow& flow, const PlayerRef& ref, const HIKARI::FrameContext& frame) {
    Player& player = *ref.player;
    const float dt = frame.fixedDt;
    const bool skipRequested = flow.debugSkipRequested;
    flow.debugSkipRequested = false;
    if (!flow.started) {
        flow.started = true;
        TakeBossStart(flow, frame.fixedTickIndex);
        Remember(flow, ref);
        if (AlreadyDone()) {
            // やり直し：終わった所から（終わりの文も出さない）。
            flow.step = kStepCount;
            flow.doneTime = kSkippedDoneTime;
            LogStep("Skip", flow, frame.fixedTickIndex);
        } else {
            BeginStep(flow, ref, frame.fixedTickIndex);
        }
        DriveSlasher(flow, player);
        return;
    }
    if (skipRequested) {
        if (flow.step < kStepCount)
            SkipAll(flow, player, ref, frame.fixedTickIndex);
        WarpToRestart(flow, frame.fixedTickIndex);
        Remember(flow, ref);
        DriveSlasher(flow, player);
        return;
    }
    if (flow.step >= kStepCount) {
        flow.doneTime += dt;
        // 壁は始めの tick に closedAtStart から決まるので、終わった後は毎 tick 開けておく。
        OpenGate(flow);
        DriveSlasher(flow, player);
        return;
    }
    flow.stepTime += dt;
    if (flow.clearTime >= 0.0f) {
        flow.clearTime += dt;
        if (flow.clearTime >= flow.clearSeconds) {
            ++flow.step;
            BeginStep(flow, ref, frame.fixedTickIndex);
        }
    } else {
        Measure(flow, ref, dt, frame.fixedTickIndex);
        if (StepDone(flow))
            FinishStep(flow, player, frame.fixedTickIndex);
    }
    Remember(flow, ref);
    DriveSlasher(flow, player);
}

// 土の場の煙：始めから出しておき、全部終わった後、プレイヤーが離れたら止める（流体域の枠を空ける）。
void ShowFieldFog(HIKARI::WorldView& world, TutorialFlow& flow, const PlayerRef& ref) {
    if (!flow.fieldFog.IsSet() || flow.fieldFogStopped)
        return;
    const HIKARI::Entity at = flow.fieldFogAt.IsAlive() ? flow.fieldFogAt : flow.target;
    HIKARI::GameProjectTransform transform{};
    if (!at.IsAlive() || !HIKARI::Extend::ObjectOf(at).GetWorldTransform(transform))
        return;
    const float distance =
        ref.player != nullptr ? std::hypot(ref.position.x - transform.position.x, ref.position.z - transform.position.z)
                              : 0.0f;
    if (flow.step >= kStepCount && distance > flow.fieldFogStopDistance) {
        if (flow.fieldFogHandle.IsValid())
            (void)world.GetVfx().Stop(flow.fieldFogHandle);
        flow.fieldFogHandle = {};
        flow.fieldFogStopped = true;
        GameLog::InfoBounded<120>("Tutorial", "FieldFogStop");
        return;
    }
    if (flow.fieldFogHandle.IsValid() && world.GetVfx().IsActive(flow.fieldFogHandle))
        return;
    HIKARI::GameProjectVfxPlayRequest play{};
    play.asset = VfxPlayback::Reference(flow.fieldFog);
    play.transform.position = transform.position;
    play.loopMode = HIKARI::GameProjectVfxLoopMode::Loop;
    VfxParameters::SetFloat(play.parameters, "input.amount", flow.fieldFogAmount);
    flow.fieldFogHandle = world.GetVfx().Play(play);
}

// デバッグで飛ばす入力（既定は Shift を押しながら P）を、押した瞬間を取りこぼさないように描画のフレームで読む。
void ReadDebugSkip(HIKARI::WorldView& world, TutorialFlow& flow) {
    // 課題の途中か、課題を終えた後でもまだ渡っていなくて移れる間だけ読む。
    if (!flow.debugSkip || flow.debugSkipAction.empty() || (flow.step >= kStepCount && WarpCrossing(flow) == nullptr))
        return;
    const HIKARI::InputView input = world.GetInput();
    if (!flow.debugSkipHoldAction.empty() && GameSession::ReadAction(input, flow.debugSkipHoldAction).down == 0u)
        return;
    if (GameSession::ReadAction(input, flow.debugSkipAction).pressed != 0u)
        flow.debugSkipRequested = true;
}

} // namespace

void TutorialFlowSystem::FixedUpdate(HIKARI::WorldView&, const HIKARI::FrameContext& frame) {
    if (OpeningRules::Blocking())
        return;
    if (!GameSession::IsPlayingFixed(frame))
        return;
    const PlayerRef player = FindPlayer();
    if (player.player == nullptr || !player.player->initialized)
        return;
    ComponentLookup::ForEachGame<TutorialFlow>(
        [&](HIKARI::ObjectView, TutorialFlow& flow) { Step(flow, player, frame); });
}

void TutorialFlowSystem::LateUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!GameSession::IsPlaying(frame))
        return;
    const PlayerRef player = FindPlayer();
    ComponentLookup::ForEachGame<TutorialFlow>([&](HIKARI::ObjectView, TutorialFlow& flow) {
        ReadDebugSkip(world, flow);
        ShowFieldFog(world, flow, player);
    });
}

} // namespace Project_TD2_2
