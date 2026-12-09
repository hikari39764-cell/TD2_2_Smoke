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
#include "../Hud/CombatHud.h"
#include "../Hud/FightEndScreen.h"
#include "../Opening/OpeningRules.h"
#include "../Player/Player.h"
#include "../Player/PlayerRules.h"
#include "BattleClock.h"
#include "FlowComponent.h"
#include "FlowCutscene.h"
#include "FlowRules.h"
#include "RetryMenu.h"
#include "../Common/GameSound.h"
#include "../Common/GameLog.h"
#include "../Common/SessionMemory.h"

namespace Project_TD2_2 {
namespace {

using GameSession::IsPlaying;

// 場面の始めの置き直し（やり直し・「ボス戦から」の戻り場所へ移す）は、初めの固定 tick に頼まれ、物理が次の tick までに
// 動かす。やり直し後の明けは、この数の固定 tick が進むまで覆ったまま待つ。
constexpr uint64_t kSettleTicks = 2;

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
    // 火弾の長さ（HUD の火の長さの分母）。ゲーム全体の値は残り秒だけなので、長さは部品の項目から読む。
    float fireShotDuration = 0.0f;
    // 空撃ち（押したのに撃てなかった）の数（砲撃の部品が数える）。
    uint64_t shotDryFires = 0;
    // プレイヤーのカメラが、置き直した体の後ろへ据わって落ち着くのを待っている。
    bool cameraSnapPending = false;
};

Actors FindActors() {
    Actors actors;
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView object, Player& player) {
        if (actors.player.value != 0)
            return;
        actors.player = object.GetHandle();
        actors.cameraSnapPending = player.cameraSnapRequested || player.cameraSnapSettleSeconds > 0.0f;
    });
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView object, Gourd& gourd) {
        if (actors.gourd.value != 0)
            return;
        actors.gourd = object.GetHandle();
        actors.fireShotDuration = GourdRules::GetFireShotDuration(gourd);
    });
    ComponentLookup::ForEachGame<GourdShot>(
        [&](HIKARI::ObjectView, GourdShot& shot) { actors.shotDryFires += shot.dryFires; });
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

// いまのシーンを読み直す（scene が空の時）か、scene へ移るのを頼む（シーンの切り替えの正式の手段）。受け付けられたら
// ボスの演出を止めて true。
bool RequestScene(HIKARI::WorldView& world, std::string_view scene, uint64_t tick) {
    char guid[64]{};
    uint32_t length = 0;
    const HIKARI::SceneFlowView sceneFlow = world.GetSceneFlow();
    if (!scene.empty()) {
        length = static_cast<uint32_t>(std::min(scene.size(), sizeof(guid) - 1));
        std::copy_n(scene.data(), length, guid);
    }
    if (!((length > 0 || sceneFlow.GetCurrentSceneAssetGuid(guid, sizeof(guid), length)) &&
          sceneFlow.RequestScene({guid, length}, {}, {}, 0, 0)))
        return false;
    StopBossShows(world);
    GameLog::InfoBounded<128>("Flow", "Restart tick=%llu scene=%s", static_cast<unsigned long long>(tick), guid);
    return true;
}

// 場面を読み直すか scene へ移る。受け付けられるまで毎 tick 頼む。
void RequestRestart(HIKARI::WorldView& world, Flow& flow, std::string_view scene = {}) {
    if (RequestScene(world, scene, flow.tick)) {
        flow.restartRequested = true;
        return;
    }
    if (flow.restartRejectedLogged)
        return;
    flow.restartRejectedLogged = true;
    Log(HIKARI::GameProjectLogLevel::Warning, "シーンの読み直しが受け付けられません。受け付けられるまで頼み直します");
}

// HUD に渡す値。プレイヤー・ヒョウタン・ボスの値は、それぞれの部品がゲーム全体の値（Params）へ書く。
HudInput ReadHudInput(const Flow& flow, const HIKARI::FrameContext& frame, const Actors& actors) {
    HudInput input;
    input.playerHealth = HIKARI::Params::GetFloat(kPlayerHealthVariable, input.playerHealth);
    input.playerMaxHealth = HIKARI::Params::GetFloat(kPlayerMaxHealthVariable, input.playerMaxHealth);
    input.playerStamina = HIKARI::Params::GetFloat(kPlayerStaminaVariable, input.playerStamina);
    input.playerMaxStamina = HIKARI::Params::GetFloat(kPlayerMaxStaminaVariable, input.playerMaxStamina);
    input.healCharges = HIKARI::Params::GetInt(kPlayerHealChargesVariable, input.healCharges);
    input.playerBurn = HIKARI::Params::GetFloat(kPlayerBurnVariable, input.playerBurn);
    input.gourdSmoke = HIKARI::Params::GetFloat(kGourdSmokeVariable, input.gourdSmoke);
    input.gourdCapacity = HIKARI::Params::GetFloat(kGourdCapacityVariable, input.gourdCapacity);
    input.fireShotSeconds = HIKARI::Params::GetFloat(kGourdFireShotVariable, input.fireShotSeconds);
    input.gourdBlocked = HIKARI::Params::GetFloat(kGourdBlockedVariable, input.gourdBlocked);
    input.fireShotDuration = actors.fireShotDuration;
    input.shotDryFires = actors.shotDryFires;
    input.bossHealth = HIKARI::Params::GetFloat(kBossHealthVariable, input.bossHealth);
    input.bossMaxHealth = HIKARI::Params::GetFloat(kBossMaxHealthVariable, input.bossMaxHealth);
    input.bossPhase = HIKARI::Params::GetInt(kBossPhaseVariable, input.bossPhase);
    input.bossPhaseSeconds = HIKARI::Params::GetFloat(kBossPhaseSecondsVariable, input.bossPhaseSeconds);
    // 演出の間（ボスが Boss.Cinematic に 1 を書いている間）と開幕の演出の間は、プレイヤーの HUD を引っ込める。ボスの
    // 条は戦いの間、ボスが「出さない」と書いている間（登場の演出の見得まで・第 3 段階）を除いて出す。決着の後は両方
    // 引っ込めて、決着の画面だけにする。
    float cinematic = 0.0f;
    cinematic = HIKARI::Params::GetFloat(kBossCinematicVariable, cinematic);
    float bossBar = 1.0f;
    bossBar = HIKARI::Params::GetFloat(kBossBarShownVariable, bossBar);
    const bool over = flow.phase == FlowPhase::Lost || flow.phase == FlowPhase::Won;
    input.playerShown = !over && cinematic < 0.5f && !OpeningRules::Blocking();
    input.bossShown = !over && flow.phase != FlowPhase::Waiting && bossBar >= 0.5f;
    const float bossName = over ? 0.0f : HIKARI::Params::GetFloat(kBossNameShownVariable, 0.0f);
    input.bossNameShown = bossName >= 0.5f;
    input.bossNameStage = bossName >= 1.5f ? 2 : 1;
    input.phase = flow.phase;
    input.restartSeconds = flow.phase == FlowPhase::Won ? flow.winRestartSeconds : flow.loseRestartSeconds;
    // やり直しの選びがある場面では、決着の画面は時刻で覆いへ沈まず、選びが出たら字を消し、選ばれたら覆う（勝ちも）。
    input.retryMenu = over && RetryMenuRules::Present();
    input.retryChosen = flow.retryChoice != 0;
    input.retryToTitle = flow.retryChoice == static_cast<int>(RetryChoice::Title);
    input.settling = flow.tick < kSettleTicks || actors.cameraSnapPending;
    input.dt = std::max(0.0f, frame.unscaledDt);
    return input;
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

// 一時停止の画面の「やり直す」のやり直し方。負けた時の選びの、いまの戦いの段の所と同じ：戦いの前はいまの場面を
// 読み直し（最後に渡った橋から）、第一形態はボス戦から、第二・第三形態はその形態から。
RetryChoice PauseRetryChoice(FlowPhase phase, int stage) {
    if (phase != FlowPhase::Fighting)
        return RetryChoice::Retry;
    if (stage >= 3)
        return RetryChoice::StageThree;
    return stage == 2 ? RetryChoice::StageTwo : RetryChoice::Boss;
}

FlowPhase PublishedPhase() { return static_cast<FlowPhase>(HIKARI::Params::GetInt(kFightStateVariable, 0)); }

// やり直しの選びを出すまでの秒（負け・勝ちから）。決着の画面があれば、その項目から読む（負けは字が出きってから、
// 勝ちは霧が字に決まってから選びへ替わる）。
float RetryMenuSeconds(bool won) {
    // 決着の画面が無い場面では、前の負けの色（画面が暗くなりきるまで 2 秒）と同じ時刻に出す。
    constexpr float kFallbackSeconds = 2.0f;
    float seconds = kFallbackSeconds;
    bool found = false;
    ComponentLookup::ForEachGame<FightEndScreen>([&](HIKARI::ObjectView, FightEndScreen& screen) {
        if (found)
            return;
        found = true;
        seconds = won ? screen.winMenuSeconds : screen.retryMenuSeconds;
    });
    return seconds;
}

// 負けた後・勝った後（やり直しの選びがある場面）：決着の画面の字が出きったら（RetryMenuSeconds）選びを出し（勝った
// 時はタイムも）、選ばれたやり直し方を Play の覚え書きに書いてから（1 度だけ）、場面を読み直すかタイトルへ移る。
void StepRetry(HIKARI::WorldView& world, const HIKARI::FrameContext& frame, Flow& flow) {
    if (flow.restartRequested)
        return;
    if (flow.retryChoice == 0) {
        const bool won = flow.phase == FlowPhase::Won;
        if (flow.phaseTicks < static_cast<uint64_t>(FlowRules::SecondsToTicks(RetryMenuSeconds(won), frame.fixedDt)))
            return;
        if (!won) {
            RetryMenuRules::Offer(!flow.engaged, flow.publishedStage);
        } else {
            const SessionMemory* memory = CurrentSessionMemory();
            RetryMenuRules::OfferWin(memory != nullptr ? BattleClock::Total(*memory) : 0.0f);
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
    if (before != FlowPhase::Lost && flow.phase == FlowPhase::Lost)
        GameSound::Play(Se::Lose);
    if (before != FlowPhase::Won && flow.phase == FlowPhase::Won)
        GameSound::Play(Se::Win);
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

void DrawFlow(HIKARI::WorldView& world, const HIKARI::FrameContext& frame, const Flow& flow) {
    const Actors actors = FindActors();
    if (actors.player.value == 0 || actors.boss.value == 0)
        return;
    CombatHud::Draw(world, ReadHudInput(flow, frame, actors));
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

bool CanLeaveFromPause() {
    const FlowPhase phase = PublishedPhase();
    return phase == FlowPhase::Waiting || phase == FlowPhase::Fighting;
}

bool LeaveFromPause(HIKARI::WorldView& world, bool toTitle) {
    if (!CanLeaveFromPause())
        return false;
    std::string_view scene;
    RetryChoice choice = RetryChoice::Title;
    if (toTitle) {
        const HIKARI::SceneAsset* title = RetryMenuRules::TitleScene();
        if (title == nullptr)
            return false;
        scene = title->guid;
    } else {
        choice = PauseRetryChoice(PublishedPhase(), HIKARI::Params::GetInt(kFightStageVariable, 1));
    }
    if (!RequestScene(world, scene, 0))
        return false;
    RememberChoice(choice);
    GameLog::InfoBounded<64>("Flow", "PauseLeave choice=%d", static_cast<int>(choice));
    return true;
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
