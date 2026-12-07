#include "FinalPhaseRules.h"

#include "FinalPhaseLens.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string_view>

#include "HIKARI/Project/SequenceView.h"
#include "../Boss/BossMath.h"
#include "../Boss/BossShowPlayback.h"
#include "../Common/ComponentLookup.h"
#include "../Common/FixedTick.h"
#include "../Common/GameLog.h"
#include "../Combat/Damageable.h"
#include "../Common/VectorMath.h"
#include "../Gourd/GourdRules.h"
#include "../Player/PlayerRules.h"
#include "FinalPhaseCues.h"
#include "FinalPhaseStage.h"
#include "SerpentChaseRules.h"
#include "SerpentHash.h"
#include "SerpentMotion.h"
#include "SerpentRules.h"

namespace Project_TD2_2 {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;

constexpr float kTiny = 1e-4f;
// 演出の間、プレイヤーの入力を止めておく長さ（毎 tick 入れ直す。tick の順がずれても途切れない）。
constexpr int kHoldTicks = 2;
// 戦いの体を消した後の大きさ（0 にすると変換が潰れるので、見えない大きさで止める）。
constexpr float kGoneScale = 0.001f;

// イベント区間の名前 → 拍。
constexpr std::array<std::string_view, kFinalCueCount> kCueNames{
    "Final.Stagger", "Final.Shot", "Final.Impact", "Final.Tip",  "Final.Gone",   "Final.Rumble", "Final.Erupt",
    "Final.Roar",    "Final.Coil", "Final.Bolt",   "Final.Flee", "Final.Summon", "Final.Mount",  "Final.Settle"};
constexpr std::string_view kBossClipPrefix = "Anim.";
constexpr std::string_view kPlayerClipPrefix = "PlayerAnim.";

void Log(const Boss& boss, const FinalPhase& final, const char* what, const char* extra) {
    GameLog::InfoBounded<320>("Boss", "Final%s tick=%llu beat=%s %s", what, static_cast<unsigned long long>(boss.tick),
                              FinalPhaseRules::BeatName(final.state.beat), extra);
}

void Enter(Boss& boss, FinalPhase& final, FinalBeat beat) {
    final.state.beat = beat;
    final.state.frame = 0;
    Log(boss, final, "Beat", "");
}

// 拍の規則を、まだ済ませていないものだけ、拍の順に済ませる。upTo は済ませてよい時刻（負なら時刻を見ずに全部）。
// 雲に乗せられなかった（次の tick にまた試す）拍で止める（後の拍を先に済ませない）。
void ActCues(BossFrame& frame, FinalPhase& final, float upTo) {
    FinalPhaseState& state = final.state;
    for (size_t c = 0; c < kFinalCueCount; ++c) {
        if (state.acted[c])
            continue;
        const FinalCue cue = static_cast<FinalCue>(c);
        if (upTo >= 0.0f && !FinalPhaseRules::CueStarted(final, cue, upTo))
            continue;
        if (!FinalPhaseCues::Act(frame, final, cue))
            return;
        state.acted[c] = true;
    }
}

bool AllActed(const FinalPhase& final) {
    return std::all_of(final.state.acted.begin(), final.state.acted.end(), [](bool acted) { return acted; });
}

void AddClip(FinalClipCues& clips, std::string_view clip, const HIKARI::GameProjectSequenceEventClip& source) {
    if (clips.count >= clips.items.size() || clip.empty())
        return;
    clips.items[clips.count++] = {std::string(clip), source.startSeconds, std::max(0.0f, source.durationSeconds)};
}

// 演技を始める：資産を流し（舞台の印・ボスの骨格の体・プレイヤーの模型・大蛇を結ぶ）、イベント区間を読む。断られたら
// 演出をせず、拍の規則を全部済ませて済みへ（すぐ追跡戦）。
void StartShow(BossFrame& frame, FinalPhase& final) {
    HIKARI::WorldView& world = frame.world;
    Boss& boss = frame.boss;
    FinalPhaseState& state = final.state;
    state.sequence = {};
    HIKARI::GameProjectSequencePlayOptions options = BossShowPlayback::PlayOptions(final.finalPlaybackRate);
    FinalPhaseStage::Bindings bindings{};
    const uint32_t bound = FinalPhaseStage::Bind(world, boss, final, bindings);
    options.bindings = bound > 0u ? bindings.data() : nullptr;
    options.bindingCount = bound;
    if (final.finalSequence.IsSet())
        state.sequence = world.GetSequence().Play(std::string_view(final.finalSequence.guid), options);
    HIKARI::GameProjectSequencePlaybackSnapshot snapshot{};
    if (!state.sequence.IsValid() || !world.GetSequence().GetSnapshot(state.sequence, snapshot)) {
        GameLog::WarnBounded<200>("Boss", "[FinalPhase] 演出の資産を流せません（%s）。演出をせず追跡戦へ入ります",
                                  !final.finalSequence.IsSet() ? "空" : final.finalSequence.guid);
        state.skipped = true;
        ActCues(frame, final, -1.0f);
        Enter(boss, final, FinalBeat::Done);
        return;
    }
    state.showTicks = BossShowPlayback::ShowTicks(snapshot.durationSeconds, options.playbackRate);
    FinalPhaseRules::ReadCues(world, state.sequence, final);
    Enter(boss, final, FinalBeat::Show);
    char extra[200]{};
    std::snprintf(extra, sizeof(extra), "handle=%llu seconds=%.2f bound=%u bossClips=%zu playerClips=%zu",
                  static_cast<unsigned long long>(state.sequence.value), static_cast<double>(snapshot.durationSeconds),
                  bound, state.bossClips.count, state.playerClips.count);
    Log(boss, final, "Sequence", extra);
}

// 飛ばす（押されたのは描画のフレームなので、次の tick に進める）：舞台がまだなら決めて置き、残りの拍の規則を全部
// 済ませて済みへ（演出を最後まで流した時と同じ終わりの姿：体は消え、大蛇は追跡戦、プレイヤーは雲の上）。
void Skip(BossFrame& frame, HIKARI::ObjectView bossObject, FinalPhase& final) {
    FinalPhaseState& state = final.state;
    state.skipRequested = false;
    state.skipped = true;
    BossShowPlayback::Stop(frame.world, state.sequence);
    if (state.beat == FinalBeat::Begin) {
        FinalPhaseStage::Choose(frame, final, bossObject);
        FinalPhaseStage::PlacePlayer(frame, final);
    }
    Log(frame.boss, final, "Skip", "");
    ActCues(frame, final, -1.0f);
    Enter(frame.boss, final, FinalBeat::Done);
}

// 大蛇の決まった道筋の時刻を、資産の時刻（Final.Erupt から）に合わせる（大蛇が現れた後、演技の間の毎 tick）。
void SyncSerpent(const FinalPhase& final) {
    const FinalCueTime& erupt = FinalPhaseRules::Cue(final, FinalCue::Erupt);
    const FinalPhaseState& state = final.state;
    if (erupt.start < 0.0f || state.ruleSeconds < erupt.start)
        return;
    const float rate = BossShowPlayback::ClampRate(final.finalPlaybackRate);
    ComponentLookup::ForEachGame<Serpent>([&](HIKARI::ObjectView, Serpent& serpent) {
        if (serpent.state.mode == SerpentMode::Scripted)
            SerpentRules::SyncScriptClock(serpent, state.ruleSeconds - erupt.start, rate);
    });
}

void StepShow(BossFrame& frame, FinalPhase& final) {
    FinalPhaseState& state = final.state;
    HIKARI::GameProjectSequencePlaybackSnapshot snapshot{};
    const bool read = frame.world.GetSequence().GetSnapshot(state.sequence, snapshot);
    if (read)
        state.ruleSeconds = snapshot.timeSeconds;
    ActCues(frame, final, state.ruleSeconds);
    SyncSerpent(final);
    const FinalCueTime& settle = FinalPhaseRules::Cue(final, FinalCue::Settle);
    const bool ended =
        !read || BossShowPlayback::ReachedEnd(snapshot) || (settle.start >= 0.0f && state.ruleSeconds >= settle.start);
    if (state.frame < state.showTicks && !ended)
        return;
    // 渡しの段へ入る時に、残りの拍の規則を済ませ、資産を止めてカメラを放す（ゲームのカメラが、演出の姿勢から混ぜた
    // 姿勢を出す。変わり目の演出と同じ）。
    ActCues(frame, final, -1.0f);
    BossShowPlayback::Stop(frame.world, state.sequence);
    Enter(frame.boss, final, FinalBeat::Settle);
}

// 追跡戦で大蛇の頭に追い付いたら、少し置いて撃破にする：第 3 段階の間は当たらないボスの HP を、ここで空にする
// （次の tick にボスが撃破になり、戦いの流れが勝ちにする）。
void WinWhenCaught(BossFrame& frame, HIKARI::ObjectView bossObject, FinalPhase& final) {
    FinalPhaseState& state = final.state;
    if (state.won)
        return;
    float caught = -1.0f;
    ComponentLookup::ForEachGame<Serpent>([&](HIKARI::ObjectView, Serpent& serpent) {
        caught = std::max(caught, SerpentChaseRules::CaughtSeconds(serpent));
    });
    if (caught < 0.0f || caught < final.finalWinDelaySeconds)
        return;
    state.won = true;
    char extra[64]{};
    std::snprintf(extra, sizeof(extra), "caught=%.3f", static_cast<double>(caught));
    FinalPhaseRules::Defeat(frame, bossObject, extra);
}

// 確かめ用の吸い込み：始めるこの秒前に、ひょうたんを置いて、流体の域を先に出す。
constexpr float kTestAbsorbLeadSeconds = 1.5f;
// 確かめ用の吸い込み：一気に引く間に、ひょうたんをふくらませる割合。
constexpr float kTestAbsorbSwell = 0.05f;
// …口の向きへ引っぱられる距離と、震えの幅 (m)。
constexpr float kTestAbsorbTug = 1.6f;
constexpr float kTestAbsorbShake = 0.22f;

// 確かめ用：追跡戦の途中で、ひょうたんを尾の先の後ろの空へ置いて、大蛇を吸い込ませる（締めの演出の吸い込みだけを見る）。
void TestAbsorb(BossFrame& frame, FinalPhase& final) {
    if (final.testAbsorbSeconds <= 0.0f)
        return;
    FinalPhaseState& state = final.state;
    ComponentLookup::ForEachGame<Serpent>([&](HIKARI::ObjectView, Serpent& serpent) {
        const SerpentState& body = serpent.state;
        if (state.testAbsorbBegun || body.mode != SerpentMode::Chase || body.spineCount < 4)
            return;
        if (state.testAbsorbPrepared) {
            if (serpent.chase.seconds >= final.testAbsorbSeconds) {
                SerpentRules::BeginAbsorb(serpent, state.testAbsorbMouth, state.testAbsorbAxis, frame.boss.tick);
                state.testAbsorbBegun = true;
            }
            return;
        }
        if (serpent.chase.seconds < final.testAbsorbSeconds - kTestAbsorbLeadSeconds)
            return;
        // 口を置く所は、吸い込みが始まる時に尾の先が来る所（今の体の上で、尾の先からその分だけ頭の側）から決める。
        const float ahead = std::min(body.speed * kTestAbsorbLeadSeconds, body.bodyLength * 0.5f);
        const HIKARI::GameProjectFloat3 tail = SerpentMotion::BodyPoint(body, body.bodyLength - ahead);
        const HIKARI::GameProjectFloat3 behind =
            VectorMath::Difference(tail, SerpentMotion::BodyPoint(body, body.bodyLength - ahead - 6.0f));
        const HIKARI::GameProjectFloat3 flat =
            VectorMath::Normalize({behind.x, 0.0f, behind.z}, HIKARI::GameProjectFloat3{0.0f, 0.0f, 1.0f});
        const HIKARI::GameProjectFloat3 side = VectorMath::Cross({0.0f, 1.0f, 0.0f}, flat);
        state.testAbsorbMouth =
            VectorMath::Add(VectorMath::Add(tail, VectorMath::Scale(side, final.testAbsorbOffset.x)),
                            VectorMath::Add(HIKARI::GameProjectFloat3{0.0f, final.testAbsorbOffset.y, 0.0f},
                                            VectorMath::Scale(flat, final.testAbsorbOffset.z)));
        state.testAbsorbAxis = VectorMath::Normalize(
            VectorMath::Difference(body.spine[body.spineCount / 2].position, state.testAbsorbMouth),
            VectorMath::Scale(flat, -1.0f));
        SerpentRules::PrepareAbsorb(serpent, state.testAbsorbMouth, state.testAbsorbAxis, frame.boss.tick);
        state.testAbsorbPrepared = true;
    });
    if (!state.testAbsorbPrepared)
        return;
    // 見た目のひょうたんを、口がその所へ来るように置き続ける（次の tick まで持つ数のフレームを頼む）。一気に引く間は、
    // 少しふくらませる。
    float surge = 0.0f;
    ComponentLookup::ForEachGame<Serpent>(
        [&](HIKARI::ObjectView, Serpent& serpent) { surge = std::max(surge, serpent.state.absorbSurge); });
    // 引きの間は、口の向き（大蛇の側）へ引っぱられ、細かく震える。
    const uint32_t seed = static_cast<uint32_t>(frame.boss.tick);
    const HIKARI::GameProjectFloat3 tug = VectorMath::Add(
        VectorMath::Scale(state.testAbsorbAxis, kTestAbsorbTug * surge),
        VectorMath::Scale(SerpentHash::Direction(SerpentHash::Mix(seed, 77u)), kTestAbsorbShake * surge));
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView, Gourd& gourd) {
        const float scale = std::max(final.testAbsorbScale, 1.0f) * (1.0f + kTestAbsorbSwell * surge);
        GourdRules::SetShowPose(gourd,
                                VectorMath::Add(VectorMath::Difference(state.testAbsorbMouth,
                                                                       VectorMath::Scale(state.testAbsorbAxis,
                                                                                         gourd.height * 0.5f * scale)),
                                                tug),
                                VectorMath::RotationFromYAxis(state.testAbsorbAxis), scale, 6);
    });
}

} // namespace

void FinalPhaseRules::Begin(Boss& boss, FinalPhase& final) {
    FinalPhaseState& state = final.state;
    state = {};
    if (!final.finalEnabled)
        return;
    state.origin = boss.ground;
    state.yaw = boss.yaw;
    // 狙いのずれのねじりは演出へ持ち込まない（骨格の体は BodyYaw で置く。変わり目の演出と同じ）。
    boss.aimTwist = 0.0f;
    boss.aimTwistTarget = 0.0f;
    Enter(boss, final, FinalBeat::Begin);
    Log(boss, final, "Begin", "");
    // 追跡戦は筋斗雲が霧を使い続ける。少ない霧で入るとすぐ雲を降ろされるので、入る時に満たす。
    if (final.finalRefillSmoke)
        ComponentLookup::ForEachGame<Gourd>([](HIKARI::ObjectView, Gourd& gourd) {
            const float added = GourdRules::AddSmoke(gourd, GourdRules::GetCapacity(gourd));
            GameLog::InfoBounded<96>("Boss", "FinalRefill added=%.2f smoke=%.2f", static_cast<double>(added),
                                     static_cast<double>(GourdRules::GetSmoke(gourd)));
        });
    // 確かめ用：演出を飛ばして追跡戦から始める（次の tick に飛ばす。押した時と同じ道）。
    if (final.testStartChase)
        state.skipRequested = true;
}

void FinalPhaseRules::Step(BossFrame& frame, HIKARI::ObjectView bossObject) {
    FinalPhase* final = frame.final;
    if (final == nullptr || final->state.beat == FinalBeat::None)
        return;
    FinalPhaseState& state = final->state;
    if (state.beat == FinalBeat::Done) {
        state.skipRequested = false;
        // 雲に乗せられないまま済みへ来た時は、乗せられるまで試し続ける。
        if (!AllActed(*final))
            ActCues(frame, *final, -1.0f);
        WinWhenCaught(frame, bossObject, *final);
        TestAbsorb(frame, *final);
        return;
    }
    if (HoldsPlayer(final) && frame.player != nullptr)
        PlayerRules::HoldForCinematic(*frame.player, kHoldTicks);
    // 体は崖から落ちて消えるので、ロックオンは外しておく（カメラが、落ちた体を追って崖の下を向かない）。
    if (frame.player != nullptr)
        PlayerRules::ReleaseLock(*frame.player);
    FinalPhaseStage::PlacePlayer(frame, *final);
    if (state.skipRequested && HoldsPlayer(final)) {
        Skip(frame, bossObject, *final);
        return;
    }
    state.skipRequested = false;
    ++state.frame;
    switch (state.beat) {
    case FinalBeat::Begin:
        FinalPhaseStage::Choose(frame, *final, bossObject);
        StartShow(frame, *final);
        return;
    case FinalBeat::Show: StepShow(frame, *final); return;
    case FinalBeat::Settle:
        if (!AllActed(*final))
            ActCues(frame, *final, -1.0f);
        if (state.frame >=
            std::max(0, static_cast<int>(std::lround(final->finalSettleSeconds * FixedTick::kPerSecond))))
            Enter(frame.boss, *final, FinalBeat::Done);
        return;
    default: return;
    }
}

void FinalPhaseRules::Defeat(BossFrame& frame, HIKARI::ObjectView bossObject, const char* extra) {
    ComponentLookup::ForEachOnObject<Damageable>(bossObject, [&](HIKARI::ObjectView, Damageable& health) {
        health.invulnerable = false;
        health.incomingScale = 1.0f;
        const bool applied = health.Apply(health.Health(), {0.0f, -1.0f, 0.0f});
        GameLog::InfoBounded<200>("Boss", "FinalWin tick=%llu %s applied=%d health=%.3f",
                                  static_cast<unsigned long long>(frame.boss.tick), extra, static_cast<int>(applied),
                                  static_cast<double>(health.Health()));
    });
}

HIKARI::GameProjectTransform FinalPhaseRules::StageTransform(const Boss& boss, const FinalPhase& final) {
    const FinalPhaseState& state = final.state;
    HIKARI::GameProjectTransform transform = BossShowPlayback::StageTransform(boss, state.origin, state.yaw);
    const Fall fall = FallAt(final, state.ruleSeconds);
    if (fall.active)
        transform.position = VectorMath::Add(transform.position, StageDirection(final, fall.offset));
    // 雲の中へ消えた後は、当たりも残さない（見えない大きさにする）。
    if (boss.bodyGone)
        transform.scale = {kGoneScale, kGoneScale, kGoneScale};
    return transform;
}

FinalPhaseRules::Fall FinalPhaseRules::FallAt(const FinalPhase& final, float seconds) {
    const FinalPhaseState& state = final.state;
    const FinalCueTime& tip = Cue(final, FinalCue::Tip);
    const float start = state.falling ? state.fallStart : tip.start;
    Fall fall;
    if (start < 0.0f || seconds < start)
        return fall;
    // 雲の中へ消えた（Final.Gone）後は落とし続けない（見えない体を、どこまでも下へ運ばない）。
    const FinalCueTime& gone = Cue(final, FinalCue::Gone);
    if (gone.start >= start)
        seconds = std::min(seconds, gone.start);
    const float t = seconds - start;
    fall.active = true;
    fall.offset = {0.0f, -0.5f * final.finalFallGravity * t * t, -final.finalFallBackSpeed * t};
    fall.angle = final.finalFallTumbleDegrees * VectorMath::kRadiansPerDegree * t;
    return fall;
}

HIKARI::GameProjectFloat3 FinalPhaseRules::StageToWorld(const FinalPhase& final, HIKARI::GameProjectFloat3 local) {
    return VectorMath::Add(final.state.origin, StageDirection(final, local));
}

HIKARI::GameProjectFloat3 FinalPhaseRules::StageDirection(const FinalPhase& final, HIKARI::GameProjectFloat3 local) {
    return VectorMath::RotateY(local, final.state.yaw);
}

float FinalPhaseRules::CueProgress(const FinalPhase& final, FinalCue cue, float seconds) {
    const FinalCueTime& time = Cue(final, cue);
    if (time.start < 0.0f || seconds < time.start)
        return 0.0f;
    if (time.length <= kTiny)
        return 1.0f;
    return std::clamp((seconds - time.start) / time.length, 0.0f, 1.0f);
}

bool FinalPhaseRules::CueStarted(const FinalPhase& final, FinalCue cue, float seconds) {
    const FinalCueTime& time = Cue(final, cue);
    return time.start >= 0.0f && seconds >= time.start;
}

const char* FinalPhaseRules::CueName(FinalCue cue) {
    const size_t index = static_cast<size_t>(cue);
    return index < kCueNames.size() ? kCueNames[index].data() : "Final.Unknown";
}

void FinalPhaseRules::ReadCues(HIKARI::WorldView& world, HIKARI::GameProjectSequencePlaybackHandle handle,
                               FinalPhase& final) {
    FinalPhaseState& state = final.state;
    state.cues.fill({});
    state.bossClips = {};
    state.playerClips = {};
    state.lens.clips = {};
    std::array<HIKARI::GameProjectSequenceEventClip, HIKARI::kGameProjectSequenceMaximumEventClips> clips{};
    const uint32_t total = world.GetSequence().GetEventClips(handle, clips.data(), static_cast<uint32_t>(clips.size()));
    const size_t count = std::min(static_cast<size_t>(total), clips.size());
    for (size_t k = 0; k < count; ++k) {
        const std::string_view name{clips[k].name};
        if (name.starts_with(kBossClipPrefix)) {
            AddClip(state.bossClips, name.substr(kBossClipPrefix.size()), clips[k]);
            continue;
        }
        if (name.starts_with(kPlayerClipPrefix)) {
            AddClip(state.playerClips, name.substr(kPlayerClipPrefix.size()), clips[k]);
            continue;
        }
        if (FinalPhaseLens::AddClip(state.lens, name, clips[k].startSeconds, clips[k].durationSeconds))
            continue;
        for (size_t c = 0; c < kFinalCueCount; ++c) {
            if (name == kCueNames[c] && state.cues[c].start < 0.0f)
                state.cues[c] = {clips[k].startSeconds, std::max(0.0f, clips[k].durationSeconds)};
        }
    }
}

const FinalClipCue* FinalPhaseRules::ClipAt(const FinalClipCues& clips, float seconds, bool holdLast) {
    // 持たない時は、区間の中にある物だけから選ぶ（後から始まった短い区間が終わっても、先に始まった長い区間を流し続ける）。
    const FinalClipCue* best = nullptr;
    for (size_t k = 0; k < clips.count; ++k) {
        const FinalClipCue& clip = clips.items[k];
        if (clip.start > seconds || (!holdLast && seconds > clip.start + clip.length))
            continue;
        if (best == nullptr || clip.start >= best->start)
            best = &clip;
    }
    return best;
}

float FinalPhaseRules::ClipProgress(const FinalClipCue& clip, float seconds) {
    return VectorMath::Clamp01((seconds - clip.start) / std::max(0.01f, clip.length));
}

const char* FinalPhaseRules::BeatName(FinalBeat beat) {
    switch (beat) {
    case FinalBeat::None: return "None";
    case FinalBeat::Begin: return "Begin";
    case FinalBeat::Show: return "Show";
    case FinalBeat::Settle: return "Settle";
    case FinalBeat::Done: return "Done";
    }
    return "Unknown";
}

} // namespace Project_TD2_2
