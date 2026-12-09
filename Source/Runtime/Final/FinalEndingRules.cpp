#include "FinalEndingRules.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Project/EnvironmentView.h"
#include "HIKARI/Project/SequenceView.h"
#include "../Audio/MusicFadeOut.h"
#include "../Boss/BossMath.h"
#include "../Boss/BossShowPlayback.h"
#include "../Common/SequenceBinding.h"
#include "../Common/ComponentLookup.h"
#include "../Common/FixedTick.h"
#include "../Common/GameLog.h"
#include "../Common/VectorMath.h"
#include "../Gourd/GourdComponent.h"
#include "../Mount/CloudMountComponent.h"
#include "../Player/PlayerLook.h"
#include "../Player/PlayerRules.h"
#include "FinalEndingMix.h"
#include "FinalEndingShots.h"
#include "FinalEndingShow.h"
#include "FinalEndingStage.h"
#include "FinalPhaseLens.h"
#include "FinalPhaseRules.h"
#include "SerpentAttacks.h"
#include "SerpentComponent.h"
#include "SerpentRules.h"

namespace Project_TD2_2 {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;

// 演出の間、プレイヤーの入力を止めておく長さと、雲へ入れる決まりの長さ（毎 tick 入れ直す。入れた tick と、使う側の
// 次の tick に届く）。
constexpr int kHoldTicks = 2;
constexpr int kLimitTicks = 2;
// tick ごとに進める時計が、資産の時刻からこれより離れたら合わせ直す (秒)。
constexpr float kResyncSeconds = 2.0f / FixedTick::kPerSecond;
// 太陽の方位を取る時の、太陽の向きの水平の長さの下限（真上・真下の太陽は方位が決まらない）。
constexpr float kSunMinFlat = 0.05f;
// ひょうたんが無い時の、口を置く高さ（中心から。m）。
constexpr float kFallbackGourdHeight = 1.0f;

constexpr std::array<std::string_view, kFinalEndingCueCount> kCueNames{"Ending.Prepare", "Ending.Absorb", "Ending.Win"};
constexpr std::string_view kPlayerClipPrefix = "PlayerAnim.";
// 資産の結びの名前：舞台の物体・プレイヤーの模型・大蛇・ひょうたん（資産のバインディングの名前と同じにする）。
constexpr const char* kStageSlot = "Stage";
constexpr const char* kPlayerSlot = "Player";
constexpr const char* kSerpentSlot = "Serpent";
constexpr const char* kGourdSlot = "Gourd";
// ゲームのカメラ：資産の最初の区間が、これの今の姿勢から最初のカメラへ混ぜる（硬く切らずに引き継ぐ）。
constexpr const char* kCameraSlot = "Camera";
// 引き継ぎで舞台の速さに使う、始めた時の速さの幅 (m/s)。上は、流体の煙が玉にならない所まで。
constexpr float kStartSpeedMin = 0.0f;
constexpr float kStartSpeedMax = 55.0f;
using Bindings = std::array<HIKARI::GameProjectSequenceBinding, 5>;

void Log(const BossFrame& frame, const FinalEnding& ending, const char* what, const char* extra) {
    GameLog::InfoBounded<400>("Boss", "Ending%s tick=%llu beat=%s %s", what,
                              static_cast<unsigned long long>(frame.boss.tick),
                              FinalEndingRules::BeatName(ending.state.beat), extra);
}

void Enter(const BossFrame& frame, FinalEnding& ending, FinalEndingBeat beat) {
    ending.state.beat = beat;
    ending.state.frame = 0;
    Log(frame, ending, "Beat", "");
}

// 始められない：警告を 1 度書き、もう始めない（追跡戦のふだんの勝ち方に任せる）。
void Fail(const BossFrame& frame, FinalEnding& ending, const char* why) {
    GameLog::WarnBounded<256>("Boss", "[FinalEnding] 締めの演出を始められません（%s）。頭に追い付いた所で勝ちにします",
                              why);
    BossShowPlayback::Stop(frame.world, ending.state.sequence);
    ending.state.sequence = {};
    Enter(frame, ending, FinalEndingBeat::Failed);
}

Serpent* FindSerpent(HIKARI::ObjectView* object) {
    Serpent* found = nullptr;
    ComponentLookup::ForEachGame<Serpent>([&](HIKARI::ObjectView view, Serpent& serpent) {
        if (found != nullptr)
            return;
        found = &serpent;
        if (object != nullptr)
            *object = view;
    });
    return found;
}

Gourd* FindGourd(HIKARI::ObjectView* object) {
    Gourd* found = nullptr;
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView view, Gourd& gourd) {
        if (found != nullptr)
            return;
        found = &gourd;
        if (object != nullptr)
            *object = view;
    });
    return found;
}

float Rate(const FinalEnding& ending) { return BossShowPlayback::ClampRate(ending.endingPlaybackRate); }

// 追跡戦で、雲に乗ったプレイヤーが大蛇の頭へ近づいた（確かめ用の秒が来た）。
bool WantsStart(const BossFrame& frame, const FinalEnding& ending, const Serpent& serpent) {
    if (frame.player == nullptr || !PlayerRules::IsRiding(*frame.player) || serpent.state.mode != SerpentMode::Chase)
        return false;
    if (ending.endingStartWithChase)
        return true;
    if (ending.testEndingAtSeconds > 0.0f && serpent.chase.seconds >= ending.testEndingAtSeconds)
        return true;
    return VectorMath::Length(VectorMath::Difference(serpent.state.headPosition, frame.playerCenter)) <=
           ending.endingTriggerDistance;
}

// 舞台が回って行く向きまでの回し分（ラジアン）：太陽の方位から endingHeroSunAngle の向きと、始めの向きの差。太陽が
// 取れなければ回さない。
float TurnToSun(HIKARI::WorldView& world, const FinalEnding& ending, float startYaw, bool& found) {
    found = false;
    HIKARI::GameProjectEnvironmentState environment{};
    if (!world.GetEnvironment().GetState(environment).Succeeded())
        return 0.0f;
    const Vec3 sun = environment.sunDirection;
    if (std::hypot(sun.x, sun.z) < kSunMinFlat)
        return 0.0f;
    found = true;
    const float hero = BossMath::YawOf(sun) + ending.endingHeroSunAngle * VectorMath::kRadiansPerDegree;
    return BossMath::WrapPi(hero - startYaw);
}

using SequenceBinding::AddBinding;
using SequenceBinding::HandleOf;

// ゲームのカメラから混ぜて引き継げるか：今の画の向きが、舞台の前から決めた角度の内にある時だけ。
bool CanBlendFromGameCamera(HIKARI::WorldView& world, const FinalEnding& ending, float startYaw) {
    HIKARI::GameProjectCameraPose pose{};
    if (!world.GetCamera().GetRenderedPose(pose))
        return false;
    const Vec3 forward = BossMath::Forward(startYaw);
    const Vec3 view = BossMath::FlatNormalize(VectorMath::Difference(pose.target, pose.eye), forward);
    const float limit = std::cos(ending.endingCameraTakeoverMaxAngle * VectorMath::kRadiansPerDegree);
    return VectorMath::Dot(view, forward) >= limit;
}

uint32_t Bind(const FinalEnding& ending, HIKARI::ObjectView serpent, bool blendFromGameCamera, Bindings& out) {
    uint32_t count = 0;
    AddBinding(out, count, kStageSlot, HandleOf(ending.endingStageObject));
    HIKARI::GameProjectObjectHandle body{};
    ComponentLookup::ForEachGame<PlayerLook>([&](HIKARI::ObjectView, PlayerLook& look) {
        if (body.value == 0u)
            body = HandleOf(look.bodyObject);
    });
    AddBinding(out, count, kPlayerSlot, body);
    AddBinding(out, count, kSerpentSlot, serpent.IsValid() ? serpent.GetHandle() : HIKARI::GameProjectObjectHandle{});
    HIKARI::ObjectView gourd{};
    if (FindGourd(&gourd) != nullptr)
        AddBinding(out, count, kGourdSlot, gourd.GetHandle());
    // ゲームのカメラを結ばなければ、資産の最初の区間（ゲームのカメラの姿勢）は使われず、最初のカメラへ切り替わる。
    if (blendFromGameCamera) {
        HIKARI::GameProjectObjectHandle camera{};
        ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView, Player& player) {
            if (camera.value == 0u)
                camera = HandleOf(player.camera);
        });
        AddBinding(out, count, kCameraSlot, camera);
    }
    return count;
}

void ReadCues(HIKARI::WorldView& world, FinalEnding& ending) {
    FinalEndingState& state = ending.state;
    state.cues.fill({});
    state.acted.fill(false);
    state.playerClips = {};
    state.lens.clips = {};
    std::array<HIKARI::GameProjectSequenceEventClip, HIKARI::kGameProjectSequenceMaximumEventClips> clips{};
    const uint32_t total =
        world.GetSequence().GetEventClips(state.sequence, clips.data(), static_cast<uint32_t>(clips.size()));
    const size_t count = std::min(static_cast<size_t>(total), clips.size());
    for (size_t k = 0; k < count; ++k) {
        const std::string_view name{clips[k].name};
        if (name.starts_with(kPlayerClipPrefix)) {
            FinalClipCues& out = state.playerClips;
            const std::string_view clip = name.substr(kPlayerClipPrefix.size());
            if (out.count < out.items.size() && !clip.empty())
                out.items[out.count++] = {std::string(clip), clips[k].startSeconds,
                                          std::max(0.0f, clips[k].durationSeconds)};
            continue;
        }
        if (FinalPhaseLens::AddClip(state.lens, name, clips[k].startSeconds, clips[k].durationSeconds))
            continue;
        for (size_t c = 0; c < kFinalEndingCueCount; ++c) {
            if (name == kCueNames[c] && state.cues[c].start < 0.0f)
                state.cues[c] = {clips[k].startSeconds, std::max(0.0f, clips[k].durationSeconds)};
        }
    }
}

// 吸い込みの口と軸（世界）：Ending.Absorb の時刻（無ければ Ending.Prepare、それも無ければ今）の、表のひょうたんの姿から。
void AbsorbPose(FinalEnding& ending) {
    FinalEndingState& state = ending.state;
    const FinalCueTime& absorb = state.cues[static_cast<size_t>(FinalEndingCue::Absorb)];
    const FinalCueTime& prepare = state.cues[static_cast<size_t>(FinalEndingCue::Prepare)];
    const float at = absorb.start >= 0.0f ? absorb.start : prepare.start >= 0.0f ? prepare.start : state.ruleSeconds;
    const FinalEndingStage::GourdPose pose = FinalEndingStage::GourdAt(state, at);
    const Gourd* gourd = FindGourd(nullptr);
    const float height = gourd != nullptr ? gourd->height : kFallbackGourdHeight;
    state.absorbAxis =
        VectorMath::Normalize(VectorMath::Rotate(pose.rotation, Vec3{0.0f, 1.0f, 0.0f}), Vec3{0.0f, 1.0f, 0.0f});
    state.absorbMouth = VectorMath::Add(pose.center, VectorMath::Scale(state.absorbAxis, height * 0.5f * pose.scale));
}

// 演技を終える時（資産の終わり・Ending.Win・飛ばした時）の撃破。1 度だけ。
void Win(BossFrame& frame, HIKARI::ObjectView bossObject, FinalEnding& ending, const char* why) {
    FinalEndingState& state = ending.state;
    if (state.won)
        return;
    state.won = true;
    char extra[96]{};
    std::snprintf(extra, sizeof(extra), "ending=%s t=%.3f", why, static_cast<double>(state.ruleSeconds));
    FinalPhaseRules::Defeat(frame, bossObject, extra);
}

void ActCue(BossFrame& frame, HIKARI::ObjectView bossObject, FinalEnding& ending, Serpent* serpent,
            FinalEndingCue cue) {
    FinalEndingState& state = ending.state;
    char extra[200]{};
    switch (cue) {
    case FinalEndingCue::Prepare:
        AbsorbPose(ending);
        if (serpent != nullptr)
            SerpentRules::PrepareAbsorb(*serpent, state.absorbMouth, state.absorbAxis, frame.boss.tick);
        break;
    case FinalEndingCue::Absorb:
        AbsorbPose(ending);
        if (serpent != nullptr) {
            SerpentRules::BeginAbsorb(*serpent, state.absorbMouth, state.absorbAxis, frame.boss.tick);
            state.absorbing = serpent->state.mode == SerpentMode::Absorbed;
        }
        break;
    case FinalEndingCue::Win: Win(frame, bossObject, ending, "cue"); break;
    default: break;
    }
    std::snprintf(extra, sizeof(extra), "cue=%s t=%.3f mouth=(%.2f,%.2f,%.2f) axis=(%.3f,%.3f,%.3f) absorbing=%d",
                  kCueNames[static_cast<size_t>(cue)].data(), static_cast<double>(state.ruleSeconds),
                  static_cast<double>(state.absorbMouth.x), static_cast<double>(state.absorbMouth.y),
                  static_cast<double>(state.absorbMouth.z), static_cast<double>(state.absorbAxis.x),
                  static_cast<double>(state.absorbAxis.y), static_cast<double>(state.absorbAxis.z),
                  static_cast<int>(state.absorbing));
    Log(frame, ending, "Cue", extra);
}

void ActCues(BossFrame& frame, HIKARI::ObjectView bossObject, FinalEnding& ending, Serpent* serpent) {
    FinalEndingState& state = ending.state;
    for (size_t c = 0; c < kFinalEndingCueCount; ++c) {
        const FinalCueTime& time = state.cues[c];
        if (state.acted[c] || time.start < 0.0f || state.ruleSeconds < time.start)
            continue;
        state.acted[c] = true;
        ActCue(frame, bossObject, ending, serpent, static_cast<FinalEndingCue>(c));
    }
}

// プレイヤー：入力を止め、雲の体を、次の tick の終わりの時刻の表の姿へ付いて行かせる（見た目は描画のフレームごとに
// 表の姿へ置くので、ここは当たりの体を遅れさせないためだけ）。降りられない。
void DrivePlayer(BossFrame& frame, FinalEnding& ending) {
    if (frame.player == nullptr)
        return;
    PlayerRules::HoldForCinematic(*frame.player, kHoldTicks);
    PlayerRules::ReleaseLock(*frame.player);
    const HIKARI::ObjectView object = frame.world.FindObject(frame.playerObject);
    CloudMount* mount = object.IsValid() ? ComponentLookup::GameOnObject<CloudMount>(object) : nullptr;
    if (mount == nullptr)
        return;
    const FinalEndingState& state = ending.state;
    const float dt = std::max(frame.dt, 1e-4f);
    const FinalEndingStage::PlayerPose target =
        FinalEndingStage::PlayerAt(state, state.tickSeconds + frame.dt * Rate(ending), ending.endingBlendPlayerSeconds);
    CloudMountExternal external;
    external.blockDismount = true;
    external.ticks = kLimitTicks;
    external.scripted = true;
    external.scriptVelocity = VectorMath::Scale(VectorMath::Difference(target.center, frame.playerCenter), 1.0f / dt);
    external.scriptBoost = target.boost;
    external.scriptFacing = BossMath::Forward(target.yaw);
    mount->external = external;
}

// 大蛇の頭を、この tick の終わりの時刻の表の位置へ置く（吸い込みの前だけ）。
void DriveSerpent(const BossFrame& frame, const FinalEnding& ending, Serpent& serpent) {
    const FinalEndingState& state = ending.state;
    if (state.absorbing)
        return;
    const float dt = std::max(frame.dt, 1e-4f);
    const float blend = ending.endingBlendSerpentSeconds;
    const Vec3 now = FinalEndingStage::HeadAt(state, state.tickSeconds, blend);
    const Vec3 next = FinalEndingStage::HeadAt(state, state.tickSeconds + frame.dt * Rate(ending), blend);
    SerpentRules::StepStaged(serpent, now, VectorMath::Scale(VectorMath::Difference(next, now), 1.0f / dt), dt);
}

// 雷の表：予兆の時刻が来た雷を大蛇へ出す。両端は落ちる時刻の舞台で世界へ移し、そこに留める（舞台は進んで行くので、
// 雷の横を通り過ぎる速さが見える。落ちる時刻には表の舞台の空間の位置に来る）。
void FireBolts(const BossFrame& frame, FinalEnding& ending, Serpent* serpent) {
    FinalEndingState& state = ending.state;
    const float rate = Rate(ending);
    for (FinalEndingBolt& bolt : state.bolts) {
        if (bolt.fired)
            continue;
        if (state.tickSeconds < bolt.strike - bolt.charge)
            continue;
        bolt.fired = true;
        if (serpent == nullptr || state.absorbing)
            continue;
        const FinalEndingStagePose stage = FinalEndingStage::StageAt(state, bolt.strike);
        const float left = std::max(bolt.strike - state.tickSeconds, 0.0f) / rate;
        (void)SerpentAttacks::AddShowBolt(*serpent, FinalEndingStage::ToWorld(stage, bolt.origin),
                                          FinalEndingStage::ToWorld(stage, bolt.target), bolt.radius, left,
                                          frame.boss.tick);
    }
}

void Trace(const BossFrame& frame, const FinalEnding& ending, const Serpent* serpent) {
    const FinalEndingState& state = ending.state;
    if (ending.traceEveryFrames <= 0 || state.frame % ending.traceEveryFrames != 0)
        return;
    const FinalEndingStagePose stage = FinalEndingStage::StageAt(state, state.tickSeconds);
    const FinalEndingStage::PlayerPose player =
        FinalEndingStage::PlayerAt(state, state.tickSeconds, ending.endingBlendPlayerSeconds);
    const Vec3 head = serpent != nullptr ? serpent->state.headPosition : Vec3{};
    const FinalEndingStage::GourdPose gourd = FinalEndingStage::GourdAt(state, state.tickSeconds);
    GameLog::InfoBounded<640>(
        "Boss",
        "EndingTrace tick=%llu t=%.3f rule=%.3f stage=(%.2f,%.2f,%.2f) yaw=%.3f player=(%.2f,%.2f,%.2f) "
        "want=(%.2f,%.2f,%.2f) off=%.3f head=(%.2f,%.2f,%.2f) headGap=%.2f boost=%.2f gourd=%d scale=%.2f mode=%s",
        static_cast<unsigned long long>(frame.boss.tick), static_cast<double>(state.tickSeconds),
        static_cast<double>(state.ruleSeconds), static_cast<double>(stage.origin.x),
        static_cast<double>(stage.origin.y), static_cast<double>(stage.origin.z), static_cast<double>(stage.yaw),
        static_cast<double>(frame.playerCenter.x), static_cast<double>(frame.playerCenter.y),
        static_cast<double>(frame.playerCenter.z), static_cast<double>(player.center.x),
        static_cast<double>(player.center.y), static_cast<double>(player.center.z),
        static_cast<double>(VectorMath::Length(VectorMath::Difference(player.center, frame.playerCenter))),
        static_cast<double>(head.x), static_cast<double>(head.y), static_cast<double>(head.z),
        static_cast<double>(VectorMath::Length(VectorMath::Difference(head, frame.playerCenter))),
        static_cast<double>(player.boost), static_cast<int>(gourd.mode), static_cast<double>(gourd.scale),
        serpent != nullptr ? SerpentRules::ModeName(serpent->state.mode) : "-");
}

void Start(BossFrame& frame, FinalEnding& ending, Serpent& serpent, HIKARI::ObjectView serpentObject) {
    HIKARI::WorldView& world = frame.world;
    FinalEndingState& state = ending.state;
    const bool firstLoad = !state.tablesTried;
    if (!FinalEndingStage::LoadTables(world, ending)) {
        Fail(frame, ending, "動きの表");
        return;
    }
    if (firstLoad)
        FinalEndingShots::Load(world, ending);
    if (!ending.endingSequence.IsSet()) {
        Fail(frame, ending, "演出の資産が空");
        return;
    }
    if (HandleOf(ending.endingStageObject).value == 0u) {
        Fail(frame, ending, "舞台の物体が無い");
        return;
    }
    // 引き継ぎの元：今のプレイヤーと頭の位置・動き。
    const HIKARI::ObjectView playerObject = world.FindObject(frame.playerObject);
    const CloudMount* mount =
        playerObject.IsValid() ? ComponentLookup::GameOnObject<CloudMount>(playerObject) : nullptr;
    state.startPlayer = frame.playerCenter;
    state.startPlayerVelocity = mount != nullptr ? mount->velocity : serpent.chase.playerVelocity;
    state.startPlayerYaw = BossMath::YawOf(PlayerRules::GetFacing(*frame.player));
    state.startHead = serpent.state.headPosition;
    state.startHeadVelocity = VectorMath::Scale(serpent.state.headForward, serpent.state.speed);
    // 舞台：プレイヤーの体の中心から、頭の方を前に始め、太陽に対して決めた向きへ回って行く。
    const float startYaw = BossMath::YawOf(BossMath::FlatNormalize(
        VectorMath::Difference(state.startHead, state.startPlayer), BossMath::Forward(state.startPlayerYaw)));
    const float turn = TurnToSun(world, ending, startYaw, state.sunFound);
    const float startSpeed = std::clamp(VectorMath::Dot(state.startPlayerVelocity, BossMath::Forward(startYaw)),
                                        kStartSpeedMin, kStartSpeedMax);
    FinalEndingStage::Build(state, state.startPlayer, startYaw, turn, startSpeed, ending.endingBlendSpeedSeconds);
    state.ruleSeconds = state.tickSeconds = state.showSeconds = 0.0f;
    state.sequenceSeen = -1.0f;
    state.sequenceStall = 0.0f;
    state.sequenceStalled = false;
    state.absorbing = state.skipRequested = state.skipped = state.won = false;
    state.filmValid = false;
    state.settleClock = 0.0f;
    for (FinalEndingBolt& bolt : state.bolts)
        bolt.fired = false;
    FinalEndingShots::Reset(world, ending);
    FinalEndingShow::PlaceStage(ending, 0.0f);

    HIKARI::GameProjectSequencePlayOptions options = BossShowPlayback::PlayOptions(ending.endingPlaybackRate);
    Bindings bindings{};
    // 追跡戦の始めから流す時は、続きの演出の最後のカットから、始めのカメラへ切って入る（ゲームのカメラからは混ぜない）。
    const bool blendIn = !ending.endingStartWithChase && CanBlendFromGameCamera(world, ending, startYaw);
    const uint32_t bound = Bind(ending, serpentObject, blendIn, bindings);
    options.bindings = bound > 0u ? bindings.data() : nullptr;
    options.bindingCount = bound;
    state.sequence = world.GetSequence().Play(std::string_view(ending.endingSequence.guid), options);
    HIKARI::GameProjectSequencePlaybackSnapshot snapshot{};
    if (!state.sequence.IsValid() || !world.GetSequence().GetSnapshot(state.sequence, snapshot)) {
        Fail(frame, ending, "演出の資産を流せない");
        return;
    }
    state.showTicks = BossShowPlayback::ShowTicks(snapshot.durationSeconds, options.playbackRate);
    // 締めの音が鳴っていない時（続きを飛ばした・続きが無かった）も、戦いの曲は消す。
    if (!FinalEndingMix::Playing())
        MusicFadeOut::Begin(ending.endingMusicFadeSeconds);
    ReadCues(world, ending);
    SerpentRules::BeginStaged(serpent, frame.boss.tick);
    Enter(frame, ending, FinalEndingBeat::Show);
    char extra[400]{};
    std::snprintf(extra, sizeof(extra),
                  "seconds=%.2f table=%.2f bound=%u clips=%zu bolts=%zu origin=(%.2f,%.2f,%.2f) yaw=%.3f turn=%.3f "
                  "sun=%d head=(%.2f,%.2f,%.2f) distance=%.2f chase=%.2f",
                  static_cast<double>(snapshot.durationSeconds),
                  static_cast<double>(FinalEndingStage::EndSeconds(state)), bound, state.playerClips.count,
                  state.bolts.size(), static_cast<double>(state.stageOrigin.x),
                  static_cast<double>(state.stageOrigin.y), static_cast<double>(state.stageOrigin.z),
                  static_cast<double>(startYaw), static_cast<double>(turn), static_cast<int>(state.sunFound),
                  static_cast<double>(state.startHead.x), static_cast<double>(state.startHead.y),
                  static_cast<double>(state.startHead.z),
                  static_cast<double>(VectorMath::Length(VectorMath::Difference(state.startHead, state.startPlayer))),
                  static_cast<double>(serpent.chase.seconds));
    Log(frame, ending, "Begin", extra);
    // 始めた tick から、雲を表へ付いて行かせる（次の tick の飛行から効く）。
    DrivePlayer(frame, ending);
}

// 演技を終える：撃破にし（まだなら）、吸い込んでいなければ大蛇を消し、資産を止めてカメラを渡す段へ。
void Finish(BossFrame& frame, HIKARI::ObjectView bossObject, FinalEnding& ending, Serpent* serpent) {
    Win(frame, bossObject, ending, "end");
    if (serpent != nullptr && !ending.state.absorbing)
        SerpentRules::Vanish(*serpent, frame.boss.tick);
    BossShowPlayback::Stop(frame.world, ending.state.sequence);
    Enter(frame, ending, FinalEndingBeat::Settle);
}

void Skip(BossFrame& frame, HIKARI::ObjectView bossObject, FinalEnding& ending, Serpent* serpent) {
    FinalEndingState& state = ending.state;
    state.skipRequested = false;
    state.skipped = true;
    BossShowPlayback::Stop(frame.world, state.sequence);
    MusicFadeOut::Finish();
    FinalEndingMix::Stop(ending.endingMixSkipFadeSeconds);
    if (serpent != nullptr)
        SerpentRules::Vanish(*serpent, frame.boss.tick);
    Log(frame, ending, "Skip", "");
    Win(frame, bossObject, ending, "skip");
    Enter(frame, ending, FinalEndingBeat::Done);
}

void StepShow(BossFrame& frame, HIKARI::ObjectView bossObject, FinalEnding& ending, Serpent* serpent) {
    FinalEndingState& state = ending.state;
    HIKARI::GameProjectSequencePlaybackSnapshot snapshot{};
    const bool read = frame.world.GetSequence().GetSnapshot(state.sequence, snapshot);
    if (read)
        state.ruleSeconds = snapshot.timeSeconds;
    // 資産の時刻は描画のフレームごとにしか進まないので、tick ごとの動きは自分の時計で進め、離れたら合わせ直す。
    state.tickSeconds += frame.dt * Rate(ending);
    if (read && std::fabs(state.tickSeconds - state.ruleSeconds) > kResyncSeconds)
        state.tickSeconds = state.ruleSeconds;
    ActCues(frame, bossObject, ending, serpent);
    if (serpent != nullptr && serpent->state.mode == SerpentMode::Staged)
        DriveSerpent(frame, ending, *serpent);
    FireBolts(frame, ending, serpent);
    DrivePlayer(frame, ending);
    Trace(frame, ending, serpent);
    const bool ended = !read || BossShowPlayback::ReachedEnd(snapshot) || state.frame >= state.showTicks;
    if (ended)
        Finish(frame, bossObject, ending, serpent);
}

} // namespace

void FinalEndingRules::Step(BossFrame& frame, HIKARI::ObjectView bossObject) {
    FinalEnding* ending = frame.ending;
    if (!Enabled(ending))
        return;
    FinalEndingState& state = ending->state;
    MusicFadeOut::Step(frame.dt);
    // 締めの音は資産の飛ばしに付いて行かないので、続きの演出を飛ばしたら止める（締めの演出とずれるため）。
    if (frame.final != nullptr && frame.final->state.outro && frame.final->state.skipped)
        FinalEndingMix::Stop(ending->endingMixSkipFadeSeconds);
    FinalEndingMix::Step(frame.dt);
    HIKARI::ObjectView serpentObject{};
    Serpent* serpent = FindSerpent(&serpentObject);
    switch (state.beat) {
    case FinalEndingBeat::None:
        state.skipRequested = false;
        if (serpent != nullptr && WantsStart(frame, *ending, *serpent))
            Start(frame, *ending, *serpent, serpentObject);
        return;
    case FinalEndingBeat::Show:
        if (state.skipRequested && ending->endingSkippable) {
            Skip(frame, bossObject, *ending, serpent);
            return;
        }
        state.skipRequested = false;
        ++state.frame;
        StepShow(frame, bossObject, *ending, serpent);
        return;
    case FinalEndingBeat::Settle:
        ++state.frame;
        if (state.frame >=
            std::max(0, static_cast<int>(std::lround(ending->endingSettleSeconds * FixedTick::kPerSecond))))
            Enter(frame, *ending, FinalEndingBeat::Done);
        return;
    default: state.skipRequested = false; return;
    }
}

const char* FinalEndingRules::BeatName(FinalEndingBeat beat) {
    switch (beat) {
    case FinalEndingBeat::None: return "None";
    case FinalEndingBeat::Show: return "Show";
    case FinalEndingBeat::Settle: return "Settle";
    case FinalEndingBeat::Done: return "Done";
    case FinalEndingBeat::Failed: return "Failed";
    }
    return "Unknown";
}

} // namespace Project_TD2_2
