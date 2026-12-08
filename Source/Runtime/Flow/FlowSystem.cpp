#include "FlowSystem.h"

#include <algorithm>
#include <cmath>

#include "HIKARI/Project/GameFlowViews.h"
#include "HIKARI/Project/ProjectLog.h"
#include "../Common/ComponentLookup.h"
#include "../Common/GameSession.h"
#include "../Boss/BossIntroComponent.h"
#include "../Boss/BossPhaseShiftComponent.h"
#include "../Boss/BossRules.h"
#include "../Boss/BossShowPlayback.h"
#include "../Gourd/GourdComponent.h"
#include "../Gourd/GourdRules.h"
#include "../Gourd/GourdShotComponent.h"
#include "../Opening/OpeningRules.h"
#include "../Player/Player.h"
#include "../Player/PlayerRules.h"
#include "BattleClock.h"
#include "FlowComponent.h"
#include "FlowCutscene.h"
#include "FlowHud.h"
#include "FlowRules.h"
#include "RetryMenu.h"
#include "../Common/GameLog.h"
#include "../Common/SessionMemory.h"

namespace Project_TD2_2 {
namespace {

using GameSession::IsPlaying;

void Log(HIKARI::GameProjectLogLevel level, const char* message) { HIKARI::WriteProjectLog(level, "Flow", message); }

const char* PhaseName(FlowPhase phase) {
    switch (phase) {
    case FlowPhase::Waiting: return "Waiting";
    case FlowPhase::Fighting: return "Fighting";
    case FlowPhase::Lost: return "Lost";
    case FlowPhase::Won: return "Won";
    }
    return "Unknown";
}

// 戦いの登場人物の物体。見つからなければ無効のまま。
struct Actors {
    HIKARI::GameProjectObjectHandle player{};
    HIKARI::GameProjectObjectHandle boss{};
    HIKARI::GameProjectObjectHandle gourd{};
    // 火弾の長さ（HUD の残り時間の条の分母）。ゲーム全体の値は残り秒だけなので、長さは部品の項目から読む。
    float fireShotDuration = 0.0f;
    // 1 発の煙（HUD の煙の条の目盛りの間隔。砲撃の部品の項目から読む）。
    float shotSmokeCost = 0.0f;
    // 空撃ち（押したのに撃てなかった）の数（砲撃の部品が数える）。
    uint64_t shotDryFires = 0;
};

Actors FindActors() {
    Actors actors;
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView object, Player&) {
        if (actors.player.value == 0)
            actors.player = object.GetHandle();
    });
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView object, Gourd& gourd) {
        if (actors.gourd.value != 0)
            return;
        actors.gourd = object.GetHandle();
        actors.fireShotDuration = GourdRules::GetFireShotDuration(gourd);
    });
    ComponentLookup::ForEachGame<GourdShot>([&](HIKARI::ObjectView, GourdShot& shot) {
        if (!(actors.shotSmokeCost > 0.0f))
            actors.shotSmokeCost = shot.smokeCost;
        actors.shotDryFires += shot.dryFires;
    });
    ComponentLookup::ForEachGame<Boss>([&](HIKARI::ObjectView object, Boss&) {
        if (actors.boss.value == 0)
            actors.boss = object.GetHandle();
    });
    return actors;
}

bool GetPosition(const HIKARI::WorldView& world, HIKARI::GameProjectObjectHandle handle,
                 HIKARI::GameProjectFloat3& out) {
    HIKARI::GameProjectTransform transform{};
    if (handle.value == 0 || !world.FindObject(handle).GetWorldTransform(transform))
        return false;
    out = transform.position;
    return true;
}

// 勝ち負けは固定 tick の中で、プレイヤーとボスの規則の値（Rules）から読む（部品が描画のフレームごとに出す
// ゲーム全体の値は HUD だけが読む）。
FlowObservation Observe(HIKARI::WorldView& world, const Actors& actors) {
    FlowObservation observation;
    HIKARI::GameProjectFloat3 playerPosition{};
    if (GetPosition(world, actors.player, playerPosition)) {
        observation.playerPresent = true;
        observation.playerHeight = playerPosition.y;
        ComponentLookup::ForEachOnObject<Player>(world.FindObject(actors.player),
                                                 [&](HIKARI::ObjectView, Player& player) {
                                                     const PlayerState state = PlayerRules::GetState(player);
                                                     observation.playerDead = state == PlayerState::Dead;
                                                     observation.playerRiding = state == PlayerState::Ride;
                                                 });
        HIKARI::GameProjectKinematicState kinematic{};
        if (world.GetMotion().GetKinematicState(actors.player.value, kinematic))
            observation.playerGrounded =
                !observation.playerRiding && (kinematic.groundState == HIKARI::GameProjectGroundState::OnGround ||
                                              kinematic.groundState == HIKARI::GameProjectGroundState::OnSteepGround);
    }
    HIKARI::GameProjectFloat3 bossPosition{};
    if (GetPosition(world, actors.boss, bossPosition)) {
        ComponentLookup::ForEachOnObject<Boss>(world.FindObject(actors.boss), [&](HIKARI::ObjectView, Boss& boss) {
            observation.bossPresent = true;
            observation.bossHealth = BossRules::GetShownHealth(boss);
            observation.bossMaxHealth = BossRules::GetShownMaxHealth(boss);
            observation.bossStage = BossRules::GetPhaseNumber(boss);
        });
        if (observation.playerPresent)
            observation.distanceToBoss =
                std::hypot(playerPosition.x - bossPosition.x, playerPosition.z - bossPosition.z);
    }
    return observation;
}

// 戦いの段階をゲーム全体の値（Params の Fight.State）へ出す。
void PublishPhase(Flow& flow) { HIKARI::Params::Set(kFightStateVariable, static_cast<int>(flow.phase)); }

// 戦いの段（ボスの段の番号）を、変わった時だけゲーム全体の値（Params の Fight.Stage）へ出す。
void PublishStage(HIKARI::WorldView& world, Flow& flow, HIKARI::GameProjectObjectHandle bossObject) {
    int stage = flow.publishedStage > 0 ? flow.publishedStage : 1;
    ComponentLookup::ForEachOnObject<Boss>(
        world.FindObject(bossObject), [&](HIKARI::ObjectView, Boss& boss) { stage = BossRules::GetPhaseNumber(boss); });
    if (stage == flow.publishedStage)
        return;
    flow.publishedStage = stage;
    HIKARI::Params::Set(kFightStageVariable, stage);
    GameLog::InfoBounded<96>("Flow", "Stage tick=%llu stage=%d", static_cast<unsigned long long>(flow.tick), stage);
}

// 戦いが始まるまで（始まる前に負けた時も）、ボスの行動を止める。止めが外れると登場が始まる。
void HoldBoss(bool hold) {
    ComponentLookup::ForEachGame<Boss>([&](HIKARI::ObjectView, Boss& boss) { BossRules::SetHeld(boss, hold); });
}

// ボスの演出（登場・変わり目）の資産を止める。演出の再生はシーンをまたいで残るので、読み直す前に止めないと、
// 読み直した後もカメラを握ったまま流れ続ける。
void StopBossShows(HIKARI::WorldView& world) {
    ComponentLookup::ForEachGame<BossIntro>(
        [&](HIKARI::ObjectView, BossIntro& intro) { BossShowPlayback::Stop(world, intro.state.sequence); });
    ComponentLookup::ForEachGame<BossPhaseShift>(
        [&](HIKARI::ObjectView, BossPhaseShift& shift) { BossShowPlayback::Stop(world, shift.state.sequence); });
}

void LogChange(const Flow& flow, FlowPhase from, const char* reason, const FlowObservation& observation) {
    GameLog::InfoBounded<256>(
        "Flow", "Phase tick=%llu from=%s to=%s reason=%s distance=%.2f playerHeight=%.2f bossHealth=%.1f",
        static_cast<unsigned long long>(flow.tick), PhaseName(from), PhaseName(flow.phase), reason,
        static_cast<double>(observation.distanceToBoss), static_cast<double>(observation.playerHeight),
        static_cast<double>(observation.bossHealth));
}

// いまのシーンを読み直す（scene が空の時）か、scene へ移る（シーンの切り替えの正式の手段）。受け付けられるまで
// 毎 tick 頼む。
void RequestRestart(HIKARI::WorldView& world, Flow& flow, std::string_view scene = {}) {
    char guid[64]{};
    uint32_t length = 0;
    const HIKARI::SceneFlowView sceneFlow = world.GetSceneFlow();
    if (!scene.empty()) {
        length = static_cast<uint32_t>(std::min(scene.size(), sizeof(guid) - 1));
        std::copy_n(scene.data(), length, guid);
    }
    if ((length > 0 || sceneFlow.GetCurrentSceneAssetGuid(guid, sizeof(guid), length)) &&
        sceneFlow.RequestScene({guid, length}, {}, {}, 0, 0)) {
        flow.restartRequested = true;
        StopBossShows(world);
        GameLog::InfoBounded<128>("Flow", "Restart tick=%llu scene=%s", static_cast<unsigned long long>(flow.tick),
                                  guid);
        return;
    }
    if (flow.restartRejectedLogged)
        return;
    flow.restartRejectedLogged = true;
    Log(HIKARI::GameProjectLogLevel::Warning, "シーンの読み直しが受け付けられません。受け付けられるまで頼み直します");
}

FlowHudValues ReadHudValues(const Actors& actors) {
    FlowHudValues values;
    // プレイヤー・ヒョウタン・ボスの値は、それぞれの部品がゲーム全体の値（Params）へ書く。
    values.playerHealth = HIKARI::Params::GetFloat(kPlayerHealthVariable, values.playerHealth);
    values.playerMaxHealth = HIKARI::Params::GetFloat(kPlayerMaxHealthVariable, values.playerMaxHealth);
    values.playerStamina = HIKARI::Params::GetFloat(kPlayerStaminaVariable, values.playerStamina);
    values.playerMaxStamina = HIKARI::Params::GetFloat(kPlayerMaxStaminaVariable, values.playerMaxStamina);
    values.healCharges = HIKARI::Params::GetInt(kPlayerHealChargesVariable, values.healCharges);
    values.playerBurn = HIKARI::Params::GetFloat(kPlayerBurnVariable, values.playerBurn);
    values.gourdSmoke = HIKARI::Params::GetFloat(kGourdSmokeVariable, values.gourdSmoke);
    values.gourdCapacity = HIKARI::Params::GetFloat(kGourdCapacityVariable, values.gourdCapacity);
    values.fireShotSeconds = HIKARI::Params::GetFloat(kGourdFireShotVariable, values.fireShotSeconds);
    values.gourdBlocked = HIKARI::Params::GetFloat(kGourdBlockedVariable, values.gourdBlocked);
    values.fireShotDuration = actors.fireShotDuration;
    values.shotSmokeCost = actors.shotSmokeCost;
    values.bossHealth = HIKARI::Params::GetFloat(kBossHealthVariable, values.bossHealth);
    values.bossMaxHealth = HIKARI::Params::GetFloat(kBossMaxHealthVariable, values.bossMaxHealth);
    values.bossPhase = HIKARI::Params::GetInt(kBossPhaseVariable, values.bossPhase);
    values.bossPhaseSeconds = HIKARI::Params::GetFloat(kBossPhaseSecondsVariable, values.bossPhaseSeconds);
    return values;
}

// 選ばれたやり直し方を Play の覚え書きに書く（場面を読み直した後の場面が読む）。戦いの時計は、第 n 形態からなら
// その形態から後だけを 0 に戻す（それより前の形態の秒は残す）。
void RememberChoice(RetryChoice choice) {
    SessionMemory* memory = CurrentSessionMemory();
    if (memory == nullptr)
        return;
    memory->restartStage = 0;
    memory->clockFromStage = 1;
    if (choice == RetryChoice::Boss) {
        // ボスの島の入口から（チュートリアルを終えたことにして、渡りの戻り場所へ移す）。
        memory->tutorialDone = true;
        memory->bossStartPending = true;
    } else if (choice == RetryChoice::StageTwo) {
        memory->restartStage = 2;
        memory->clockFromStage = 2;
    } else if (choice == RetryChoice::StageThree) {
        memory->restartStage = 3;
        memory->clockFromStage = 3;
    }
}

// 負けた後・勝った後（やり直しの選びがある場面）：画面の色が濃くなりきったら選びを出し（勝った時はタイムも）、
// 選ばれたやり直し方を Play の覚え書きに書いてから（1 度だけ）、場面を読み直すかタイトルへ移る。
void StepRetry(HIKARI::WorldView& world, const HIKARI::FrameContext& frame, Flow& flow) {
    if (flow.restartRequested)
        return;
    if (flow.retryChoice == 0) {
        const bool won = flow.phase == FlowPhase::Won;
        const float fadeSeconds = won ? flow.winFadeSeconds : flow.loseFadeSeconds;
        if (flow.phaseTicks < static_cast<uint64_t>(FlowRules::SecondsToTicks(fadeSeconds, frame.fixedDt)))
            return;
        const HIKARI::Color backdrop =
            won ? HIKARI::Color{flow.winColor.r, flow.winColor.g, flow.winColor.b, flow.winOpacity}
                : HIKARI::Color{flow.loseColor.r, flow.loseColor.g, flow.loseColor.b, flow.loseOpacity};
        if (!won) {
            RetryMenuRules::Offer(!flow.engaged, flow.publishedStage, backdrop);
        } else {
            const SessionMemory* memory = CurrentSessionMemory();
            RetryMenuRules::OfferWin(memory != nullptr ? BattleClock::Total(*memory) : 0.0f, backdrop);
        }
        const RetryChoice choice = RetryMenuRules::Take();
        if (choice == RetryChoice::None)
            return;
        flow.retryChoice = static_cast<int>(choice);
        RememberChoice(choice);
    }
    if (static_cast<RetryChoice>(flow.retryChoice) != RetryChoice::Title) {
        RequestRestart(world, flow);
        return;
    }
    const HIKARI::SceneAsset* title = RetryMenuRules::TitleScene();
    if (title == nullptr) {
        if (!flow.restartRejectedLogged) {
            flow.restartRejectedLogged = true;
            Log(HIKARI::GameProjectLogLevel::Warning, "やり直しの選びの「タイトルに戻るで移る場面」が空です");
        }
        return;
    }
    RequestRestart(world, flow, std::string_view(title->guid));
}

// 戦いの時計：戦いが始まった tick に戻す所を戻し、戦っている間（演出・ポーズの間を除く）だけ、いまの形態の秒を
// 進める。勝った tick に合計を記録へ書く。合計はゲーム全体の値（Fight.Seconds）へ出す。
void StepClock(const HIKARI::FrameContext& frame, const Flow& flow, FlowPhase before) {
    SessionMemory* memory = CurrentSessionMemory();
    if (memory == nullptr)
        return;
    if (before != FlowPhase::Fighting && flow.phase == FlowPhase::Fighting)
        BattleClock::Begin(*memory);
    if (flow.phase == FlowPhase::Fighting && !frame.paused && !FlowCutscene::Playing())
        BattleClock::Advance(*memory, flow.publishedStage, frame.fixedDt);
    const float total = BattleClock::Total(*memory);
    if (before == FlowPhase::Fighting && flow.phase == FlowPhase::Won)
        GameLog::InfoBounded<160>(
            "Flow", "ClockClear tick=%llu total=%.3f stage1=%.3f stage2=%.3f stage3=%.3f",
            static_cast<unsigned long long>(flow.tick), static_cast<double>(total),
            static_cast<double>(memory->stageSeconds[1]), static_cast<double>(memory->stageSeconds[2]),
            static_cast<double>(memory->stageSeconds[3]));
    HIKARI::Params::Set(kFightSecondsVariable, total);
}

void StepFlow(HIKARI::WorldView& world, const HIKARI::FrameContext& frame, Flow& flow) {
    const Actors actors = FindActors();
    // プレイヤーとボスの両方がいる場面だけで流れを進める。
    if (actors.player.value == 0 || actors.boss.value == 0)
        return;
    const FlowObservation observation = Observe(world, actors);
    const FlowPhase before = flow.phase;
    const char* reason = FlowRules::Step(flow, observation);
    if (reason != nullptr)
        LogChange(flow, before, reason, observation);
    if (reason != nullptr || flow.tick == 1)
        PublishPhase(flow);
    PublishStage(world, flow, actors.boss);
    StepClock(frame, flow, before);
    HoldBoss(!flow.engaged);
    if ((flow.phase == FlowPhase::Lost || flow.phase == FlowPhase::Won) && RetryMenuRules::Present()) {
        StepRetry(world, frame, flow);
        return;
    }
    if (!flow.restartRequested && FlowRules::IsRestartDue(flow, frame.fixedDt))
        RequestRestart(world, flow);
}

void DrawFlow(HIKARI::WorldView& world, const HIKARI::FrameContext& frame, Flow& flow) {
    const Actors actors = FindActors();
    if (actors.player.value == 0 || actors.boss.value == 0)
        return;
    FlowHudValues values = ReadHudValues(actors);
    // 空撃ち：数が増えたフレームから秒を数え直す。足りないのは、砲撃の見方と同じ順（スタミナが先）で決める。
    if (!flow.dryFirePrimed || actors.shotDryFires < flow.seenDryFires) {
        flow.dryFirePrimed = true;
        flow.seenDryFires = actors.shotDryFires;
    } else if (actors.shotDryFires != flow.seenDryFires) {
        flow.seenDryFires = actors.shotDryFires;
        flow.dryFireSeconds = 0.0f;
        flow.dryFireStamina = !(values.playerStamina > 0.0f);
    } else {
        flow.dryFireSeconds = std::min(1000.0f, flow.dryFireSeconds + std::max(0.0f, frame.unscaledDt));
    }
    values.dryFireSeconds = flow.dryFireSeconds;
    values.dryFireStamina = flow.dryFireStamina;
    const HIKARI::UiView ui = world.GetUi();
    // 登場の演出の間（ボスが Boss.Cinematic に 1 を書いている間）と開幕の演出の間は、プレイヤーの条を出さない（画面を
    // 演出だけにする）。
    float cinematic = 0.0f;
    cinematic = HIKARI::Params::GetFloat(kBossCinematicVariable, cinematic);
    bool accepted = cinematic >= 0.5f || OpeningRules::Blocking() || FlowHud::DrawPlayer(ui, flow, values);
    // ボスの HP の条：戦いの間。ボスが「出さない」と書いている間（登場の演出の見得まで）は出さない。
    float bossBar = 1.0f;
    bossBar = HIKARI::Params::GetFloat(kBossBarShownVariable, bossBar);
    if (flow.phase != FlowPhase::Waiting && bossBar >= 0.5f)
        accepted = FlowHud::DrawBoss(ui, flow, values) && accepted;
    // やり直しの選びが出ている間は、画面の色は選びが描く（選びの字の下に敷くため）。
    if (!RetryMenuRules::Shown())
        accepted = FlowHud::DrawFade(ui, flow, FlowRules::GetFade(flow, frame.fixedDt)) && accepted;
    if (accepted || flow.hudRejectedLogged)
        return;
    flow.hudRejectedLogged = true;
    Log(HIKARI::GameProjectLogLevel::Warning, "HUD の矩形が受け付けられませんでした（描画の準備ができていない）");
}

} // namespace

namespace FlowSystem {

void FixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame, Flow& fallback) {
    if (!IsPlaying(frame) || frame.fixedDt <= 0.0f)
        return;
    bool placed = false;
    ComponentLookup::ForEachGame<Flow>([&](HIKARI::ObjectView, Flow& flow) {
        placed = true;
        StepFlow(world, frame, flow);
    });
    if (!placed)
        StepFlow(world, frame, fallback);
}

void LateUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame, Flow& fallback) {
    if (!IsPlaying(frame))
        return;
    bool placed = false;
    ComponentLookup::ForEachGame<Flow>([&](HIKARI::ObjectView, Flow& flow) {
        placed = true;
        DrawFlow(world, frame, flow);
    });
    if (!placed)
        DrawFlow(world, frame, fallback);
}

} // namespace FlowSystem
} // namespace Project_TD2_2
