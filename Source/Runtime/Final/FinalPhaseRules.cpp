#include "FinalPhaseRules.h"

#include "FinalPhaseLens.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string_view>

#include "HIKARI/Project/SequenceView.h"
#include "../Audio/BattleMusic.h"
#include "../Boss/BossMath.h"
#include "../Boss/BossShowPlayback.h"
#include "../BossBody/BossCinematicFx.h"
#include "../Common/ComponentLookup.h"
#include "../Common/FixedTick.h"
#include "../Common/GameLog.h"
#include "../Combat/Damageable.h"
#include "../Common/VectorMath.h"
#include "../Gourd/GourdRules.h"
#include "../Gourd/GourdShotComponent.h"
#include "../Gourd/GourdShotRules.h"
#include "../Gourd/GourdShotVisuals.h"
#include "../Player/PlayerRules.h"
#include "FinalCoilShow.h"
#include "FinalEndingMix.h"
#include "FinalEndingRules.h"
#include "FinalPhaseCues.h"
#include "FinalPhaseStage.h"
#include "SerpentArena.h"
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
    "Final.Stagger", "Final.Shot",  "Final.Impact", "Final.Tip",   "Final.Gone",
    "Final.Rumble",  "Final.Erupt", "Final.Roar",   "Final.Coil",  "Final.Bolt",
    "Final.Flee",    "Final.Glare", "Final.Fight", "Final.Summon", "Final.Mount", "Final.Settle"};
constexpr std::string_view kBossClipPrefix = "Anim.";
constexpr std::string_view kPlayerClipPrefix = "PlayerAnim.";
// 第三形態の曲を上げる所のイベント区間の名前（戦いの曲 BattleMusic へ合図する）。
constexpr std::string_view kMusicCueName = "Music";
// 前の曲を消し始める区間の名前（区間の長さで消えきる）。
constexpr std::string_view kMusicOutCueName = "MusicOut";
// 曲と環境の音を下げる区間の名前の頭（中身は ShowSoundDuck が読む）。
constexpr std::string_view kDuckPrefix = "Duck.";

void Log(const Boss& boss, const FinalPhase& final, const char* what, const char* extra) {
    GameLog::InfoBounded<320>("Boss", "Final%s tick=%llu beat=%s %s", what, static_cast<unsigned long long>(boss.tick),
                              FinalPhaseRules::BeatName(final.state.beat), extra);
}

void Enter(Boss& boss, FinalPhase& final, FinalBeat beat) {
    final.state.beat = beat;
    final.state.frame = 0;
    Log(boss, final, "Beat", "");
}

// 島の上の戦いをするか（項目が入っていて、資産に Final.Fight がある。資産を読む前は項目だけで決める）。
bool GroundFight(const FinalPhase& final) { return final.finalGroundFight && !final.state.fightMissing; }

// 今の部分で済ませてよい最後の拍：島の上の戦いの入り（続きに入る前）は Final.Fight まで、ほかは全部。
size_t CueLimit(const FinalPhase& final) {
    if (GroundFight(final) && !final.state.outro)
        return static_cast<size_t>(FinalCue::Fight) + 1;
    return kFinalCueCount;
}

// 拍の規則を、まだ済ませていないものだけ、拍の順に済ませる。upTo は済ませてよい時刻（負なら時刻を見ずに全部）。
// 島の上の戦いの入りでは Final.Fight より後の拍（雲を呼ぶ・乗る・追跡戦）は済ませない。
// 雲に乗せられなかった（次の tick にまた試す）拍で止める（後の拍を先に済ませない）。
void ActCues(BossFrame& frame, FinalPhase& final, float upTo) {
    FinalPhaseState& state = final.state;
    const size_t limit = CueLimit(final);
    for (size_t c = 0; c < limit; ++c) {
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
    const auto end = final.state.acted.begin() + static_cast<std::ptrdiff_t>(CueLimit(final));
    return std::all_of(final.state.acted.begin(), end, [](bool acted) { return acted; });
}

// 拍の規則を全部済ませた後に入る段：島の上の戦いの入りなら戦い、ほかは済み。
FinalBeat AfterSettle(const FinalPhase& final) {
    return GroundFight(final) && !final.state.outro ? FinalBeat::Fight : FinalBeat::Done;
}

void AddClip(FinalClipCues& clips, std::string_view clip, const HIKARI::GameProjectSequenceEventClip& source) {
    if (clips.count >= clips.items.size() || clip.empty())
        return;
    clips.items[clips.count++] = {std::string(clip), source.startSeconds, std::max(0.0f, source.durationSeconds)};
}

// 演技を始める：資産を from 秒から流し（舞台の印・ボスの骨格の体・プレイヤーの模型・大蛇を結ぶ）、イベント区間を読む。
// 断られたら演出をせず、拍の規則を全部済ませて次の段へ（島の上の戦いの入りなら戦い、ほかは済み＝すぐ追跡戦）。
void StartShow(BossFrame& frame, FinalPhase& final, float from) {
    HIKARI::WorldView& world = frame.world;
    Boss& boss = frame.boss;
    FinalPhaseState& state = final.state;
    state.sequence = {};
    HIKARI::GameProjectSequencePlayOptions options = BossShowPlayback::PlayOptions(final.finalPlaybackRate);
    options.startTimeSeconds = std::max(0.0f, from);
    FinalPhaseStage::Bindings bindings{};
    const uint32_t bound = FinalPhaseStage::Bind(world, boss, final, bindings);
    options.bindings = bound > 0u ? bindings.data() : nullptr;
    options.bindingCount = bound;
    if (final.finalSequence.IsSet())
        state.sequence = world.GetSequence().Play(std::string_view(final.finalSequence.guid), options);
    HIKARI::GameProjectSequencePlaybackSnapshot snapshot{};
    if (!state.sequence.IsValid() || !world.GetSequence().GetSnapshot(state.sequence, snapshot)) {
        GameLog::WarnBounded<200>("Boss", "[FinalPhase] 演出の資産を流せません（%s）。演出をせず次へ進みます",
                                  !final.finalSequence.IsSet() ? "空" : final.finalSequence.guid);
        state.skipped = true;
        ActCues(frame, final, -1.0f);
        Enter(boss, final, AfterSettle(final));
        return;
    }
    state.showTicks =
        BossShowPlayback::ShowTicks(snapshot.durationSeconds - options.startTimeSeconds, options.playbackRate);
    state.ruleSeconds = snapshot.timeSeconds;
    state.showSeconds = snapshot.timeSeconds;
    FinalPhaseRules::ReadCues(world, state.sequence, final);
    if (final.finalGroundFight && !state.outro && FinalPhaseRules::Cue(final, FinalCue::Fight).start < 0.0f) {
        state.fightMissing = true;
        GameLog::WarnBounded<200>("Boss", "[FinalPhase] 演出の資産に Final.Fight がありません。島の上の戦いをせず、"
                                          "これまでどおり演出の後すぐ追跡戦へ入ります");
    }
    Enter(boss, final, FinalBeat::Show);
    char extra[200]{};
    std::snprintf(extra, sizeof(extra), "handle=%llu seconds=%.2f from=%.2f bound=%u bossClips=%zu playerClips=%zu",
                  static_cast<unsigned long long>(state.sequence.value), static_cast<double>(snapshot.durationSeconds),
                  static_cast<double>(snapshot.timeSeconds), bound, state.bossClips.count, state.playerClips.count);
    Log(boss, final, "Sequence", extra);
}

// 入りを飛ばした時も、咆哮で吹き飛ばす所と、ひょうたんの目覚めのカットは見せる：にらむ拍の少し手前から流し直す（その間と、
// 咆哮・目覚めの間に、もう一度押せば、戦いの始めまで飛ばす）。そこまでの拍は、飛ばした時の形で済ませる（雷は落とさない）。流し直したら true。
bool SkipToBlast(BossFrame& frame, HIKARI::ObjectView bossObject, FinalPhase& final) {
    FinalPhaseState& state = final.state;
    if (state.softSkipped || state.outro || !final.finalSkipKeepsBlast || !final.finalBlastEnabled ||
        !final.finalGroundFight || (state.beat != FinalBeat::Begin && state.beat != FinalBeat::Show))
        return false;
    if (state.beat == FinalBeat::Begin) {
        FinalPhaseStage::Choose(frame, final, bossObject);
        FinalPhaseStage::PlacePlayer(frame, final);
        // 拍の時刻を読むために、資産を一度流す。
        StartShow(frame, final, 0.0f);
        if (state.beat != FinalBeat::Show)
            return true;
    }
    if (!GroundFight(final))
        return false;
    const FinalCueTime& glare = FinalPhaseRules::Cue(final, FinalCue::Glare);
    const FinalCueTime& fight = FinalPhaseRules::Cue(final, FinalCue::Fight);
    const float anchor = glare.start >= 0.0f ? glare.start : fight.start;
    const float from = anchor - std::max(final.finalSkipLeadSeconds, 0.0f);
    // もうその先まで流れている時は、ふつうに飛ばす。
    if (anchor < 0.0f || from <= 0.0f || state.ruleSeconds >= from)
        return false;
    BossShowPlayback::Stop(frame.world, state.sequence);
    state.skipped = true;
    ActCues(frame, final, from);
    state.skipped = false;
    state.softSkipped = true;
    state.skipRequested = false;
    StartShow(frame, final, from);
    Log(frame.boss, final, "SkipSoft", "");
    return true;
}

// 飛ばす（押されたのは描画のフレームなので、次の tick に進める）：舞台がまだなら決めて置き、残りの拍の規則を全部
// 済ませて次の段へ（演出を最後まで流した時と同じ終わりの姿。入りなら体は消え大蛇は島の外周、続きなら大蛇は追跡戦、
// プレイヤーは雲の上）。
void Skip(BossFrame& frame, HIKARI::ObjectView bossObject, FinalPhase& final) {
    FinalPhaseState& state = final.state;
    if (SkipToBlast(frame, bossObject, final))
        return;
    state.skipRequested = false;
    state.skipped = true;
    if (state.beat == FinalBeat::Begin) {
        FinalPhaseStage::Choose(frame, final, bossObject);
        FinalPhaseStage::PlacePlayer(frame, final);
        // 拍の時刻（続きを流し始める Final.Fight など）を読むために、資産を一度流してすぐ止める。
        StartShow(frame, final, 0.0f);
    }
    BossShowPlayback::Stop(frame.world, state.sequence);
    Log(frame.boss, final, "Skip", "");
    ActCues(frame, final, -1.0f);
    // 飛ばした時も、島の上の戦いは場の真ん中から始める（最後まで見た時と同じ所へ置く）。咆哮で吹き飛んでいる途中なら、その時に
    // 決めた所へ。
    if (final.finalBlastEnabled && GroundFight(final) && !state.outro) {
        bool planned = state.blast;
        ComponentLookup::ForEachGame<Serpent>([&](HIKARI::ObjectView, Serpent& serpent) {
            if (!planned)
                planned = FinalPhaseStage::PlanBlast(frame, final, serpent.arenaCenterX, serpent.arenaCenterZ);
            SerpentArena::EndStare(serpent, frame.boss.tick);
        });
        if (planned)
            FinalPhaseStage::PlaceAt(frame, state.fightAt, {-state.blastAway.x, 0.0f, -state.blastAway.z});
    }
    state.blast = false;
    state.blastRoar.Stop();
    Enter(frame.boss, final, AfterSettle(final));
    // 画面の色も、飛ばした先の色へすぐ切り替える（島の暗さを寄せずに合わせる）。
    state.gloomSnap = true;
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

// 着いた所の土ぼこりの大きさ（頭の叩きつけを 1 として）。
constexpr float kBlastDustScale = 0.3f;
// 吹き飛びの放物線：頂点に届く時・着地する時（飛行の割合）。着地の後は、残りを地面で転がって止まる。
constexpr float kBlastApexAt = 0.4f;
constexpr float kBlastLandAt = 0.78f;
// 吹き飛ぶカットへ切る、この tick 前に飛び始める（動きの途中で切る。切った先で、同じ飛びがそのまま続く）。
constexpr int kBlastLeadTicks = 6;
// 吠える大蛇の頭：吠えながらプレイヤーの方へ突き出す長さ・下げる高さ (m) と、その秒、頭を反らす傾き（水平 1 に対する上）。
constexpr float kRoarThrustMeters = 8.0f;
constexpr float kRoarThrustDrop = 1.5f;
constexpr float kRoarThrustSeconds = 0.55f;
constexpr float kRoarSkyward = 0.26f;
// 目覚めのカットの間に、大蛇の頭が向き合う所へ着くまでの秒。
constexpr float kFaceOffSeconds = 1.6f;

// 入りの最後の咆哮で吹き飛ばす（渡しの段でする）：始める時に、飛ばす先を決めて、大蛇を吠えさせる。
void BeginBlast(BossFrame& frame, FinalPhase& final) {
    FinalPhaseState& state = final.state;
    state.blast = false;
    state.blastPlaced = false;
    state.blastThrown = false;
    state.blastLanded = false;
    state.blastFramed = false;
    state.awakenIgnited = false;
    state.awakenCut = false;
    state.awakenFramed = false;
    state.blastLandedFrame = -1;
    state.awakenIgnitedFrame = -1;
    if (!final.finalBlastEnabled || !GroundFight(final) || state.outro || state.skipped)
        return;
    ComponentLookup::ForEachGame<Serpent>([&](HIKARI::ObjectView, Serpent& serpent) {
        if (state.blast)
            return;
        state.blast = FinalPhaseStage::PlanBlast(frame, final, serpent.arenaCenterX, serpent.arenaCenterZ);
        if (!state.blast)
            return;
        SerpentRules::Roar(serpent, frame.boss.tick);
        // 頭をプレイヤーの方へ突き出しながら、反らして吠える（そのまま、吹き飛ぶカットの間もそこで構える）。
        const Vec3 head = serpent.state.headPosition;
        const Vec3 toward = VectorMath::Normalize({state.blastFrom.x - head.x, 0.0f, state.blastFrom.z - head.z},
                                                  {state.blastAway.x, 0.0f, state.blastAway.z});
        SerpentArena::Stare(serpent,
                            VectorMath::Add(VectorMath::Add(head, VectorMath::Scale(toward, kRoarThrustMeters)),
                                            Vec3{0.0f, -kRoarThrustDrop, 0.0f}),
                            kRoarThrustSeconds, kRoarSkyward, frame.boss.tick);
    });
    if (!state.blast)
        return;
    state.settleClock = 0.0f;
    BossCinematicFx::Shake(frame.boss, final.finalBlastShake);
    // 吠えた声（資産はもう止まっていて、資産の音は鳴らない）。
    state.blastRoar = {};
    if (final.finalBlastRoarSound.IsSet() && final.finalBlastRoarVolume > 0.0f)
        state.blastRoar = HIKARI::Audio::Play(final.finalBlastRoarSound, final.finalBlastRoarVolume);
    Log(frame.boss, final, "Blast", "");
}

// 吹き飛ばす咆哮の声を、目覚めのカットへ切る所までに消す（目覚めの閃きを声で埋めない）。目覚めのカットが無ければ
// 声の終わりまで鳴らす。
void FadeBlastRoar(FinalPhase& final) {
    FinalPhaseState& state = final.state;
    if (!state.blastRoar.IsPlaying() || FinalPhaseRules::AwakenLength(final) <= 0.0f)
        return;
    const float left = FinalPhaseRules::AwakenStart(final) - static_cast<float>(state.frame) / FixedTick::kPerSecond;
    const float fade = std::max(final.finalBlastRoarFadeSeconds, 0.0f);
    if (left <= 0.0f) {
        state.blastRoar.Stop();
        return;
    }
    if (left < fade) {
        const float gain = left / fade;
        state.blastRoar.SetVolume(final.finalBlastRoarVolume * gain * gain);
    }
}

// 渡しの段の毎 tick：にらむカットのまま吠えた後、プレイヤーをその場から内へ吹き飛ばし（飛び始めた所で切る）、着いた所に
// 土ぼこりを出す。目覚めのカットへ切る時に、戦いを始める場の真ん中の側へ置き直し、大蛇の頭を、向き合う所へ動かす。終わる
// まで、入力は止めておく。
void StepBlast(BossFrame& frame, FinalPhase& final) {
    FinalPhaseState& state = final.state;
    if (!state.blast || frame.player == nullptr)
        return;
    PlayerRules::HoldForCinematic(*frame.player, kHoldTicks);
    // 演出の間（吹き飛ばし・目覚めのカット・ゲームのカメラへ渡すまで）は、大蛇に技を出させない：プレイヤーは動けない。
    ComponentLookup::ForEachGame<Serpent>([&](HIKARI::ObjectView, Serpent& serpent) { serpent.ground.holdTicks = kHoldTicks; });
    PlayerBlowShape shape;
    shape.frames = std::max(final.finalBlastFlyFrames, 8);
    shape.height = std::max(final.finalBlastFlyHeight, 0.0f);
    shape.easePower = std::max(final.finalBlastFlyEase, 1.0f);
    shape.apexAt = kBlastApexAt;
    shape.landAt = kBlastLandAt;
    if (!state.blastThrown) {
        const int cut = std::max(1, static_cast<int>(std::lround(final.finalBlastCutSeconds * FixedTick::kPerSecond)));
        if (state.frame < cut - kBlastLeadTicks)
            return;
        state.blastThrown = true;
        state.blastThrownFrame = state.frame;
        PlayerRules::BlowBack(*frame.player, state.blastAway,
                              std::hypot(state.blastFrom.x - state.blastLand.x, state.blastFrom.z - state.blastLand.z), shape);
        return;
    }
    if (!state.blastLanded &&
        state.frame >= state.blastThrownFrame + static_cast<int>(std::lround(kBlastLandAt * static_cast<float>(shape.frames)))) {
        state.blastLanded = true;
        state.blastLandedFrame = state.frame;
        if (final.finalBlastLandShake > 0.0f)
            BossCinematicFx::Shake(frame.boss, final.finalBlastLandShake);
        ComponentLookup::ForEachGame<Serpent>([&](HIKARI::ObjectView, Serpent& serpent) {
            ++serpent.state.slamSerial;
            serpent.state.slamAt = state.blastLand;
            serpent.state.slamScale = kBlastDustScale;
        });
    }
    const float clock = static_cast<float>(state.frame) / FixedTick::kPerSecond;
    const float start = FinalPhaseRules::AwakenStart(final);
    if (!state.blastPlaced) {
        if (clock < start)
            return;
        // 目覚めのカットへ切る所（近い画なので、まわりの景色が替わっても分からない）：戦いを始める所へ置く。
        state.blastPlaced = true;
        FinalPhaseStage::PlaceAt(frame, state.fightAt, {-state.blastAway.x, 0.0f, -state.blastAway.z});
        ComponentLookup::ForEachGame<Serpent>([&](HIKARI::ObjectView, Serpent& serpent) {
            SerpentArena::Stare(serpent, state.faceOffAt, kFaceOffSeconds, 0.0f, frame.boss.tick);
        });
        return;
    }
    // ひょうたんの目覚めのカット：決めた時刻に、口から屈折の輪と閃きを広げて揺らす（ここから、目覚めた砲撃になる）。
    const float awaken = FinalPhaseRules::AwakenLength(final);
    const float ignite = start + std::min(final.finalAwakenIgniteSeconds, awaken);
    if (awaken > 0.0f && !state.awakenIgnited && clock >= ignite) {
        state.awakenIgnited = true;
        state.awakenIgnitedFrame = state.frame;
        ComponentLookup::ForEachGame<GourdShot>(
            [&](HIKARI::ObjectView, GourdShot& shot) { GourdShotVisuals::NotifyIgnite(shot); });
        if (final.finalAwakenStopFrames > 0)
            BossCinematicFx::HitStop(frame.boss, final.finalAwakenStopFrames);
        if (final.finalAwakenShake > 0.0f)
            BossCinematicFx::Shake(frame.boss, final.finalAwakenShake);
        Log(frame.boss, final, "Awaken", "");
    }
}

void StepShow(BossFrame& frame, FinalPhase& final) {
    FinalPhaseState& state = final.state;
    HIKARI::GameProjectSequencePlaybackSnapshot snapshot{};
    const bool read = frame.world.GetSequence().GetSnapshot(state.sequence, snapshot);
    if (read)
        state.ruleSeconds = snapshot.timeSeconds;
    ActCues(frame, final, state.ruleSeconds);
    // 第二形態の曲を消し始める所（ボスが崖から落ちきった所。区間の長さで消えきる）。「Music」を過ぎてから（一度押しで
    // 飛ばした時）と締めの演出では頼まない。
    if (!state.musicOutCued && state.musicOutSeconds >= 0.0f && state.ruleSeconds >= state.musicOutSeconds) {
        state.musicOutCued = true;
        if (!state.outro && (state.musicSeconds < 0.0f || state.ruleSeconds < state.musicSeconds))
            FadeOutBattleMusic(state.musicOutLength);
    }
    // 第三形態の曲へ入れ替える所（黒い煙が噴き上がる所）。飛ばした時は、戦いの曲が演出の終わりで入れ替える。
    if (!state.musicCued && state.musicSeconds >= 0.0f && state.ruleSeconds >= state.musicSeconds) {
        state.musicCued = true;
        CueBattleMusic();
    }
    SyncSerpent(final);
    // 入りは Final.Fight（島の上の戦いの時）、ほかは Final.Settle で渡しへ。
    const bool fightPart = GroundFight(final) && !state.outro;
    const FinalCueTime& settle = FinalPhaseRules::Cue(final, fightPart ? FinalCue::Fight : FinalCue::Settle);
    const bool ended =
        !read || BossShowPlayback::ReachedEnd(snapshot) || (settle.start >= 0.0f && state.ruleSeconds >= settle.start);
    if (state.frame < state.showTicks && !ended)
        return;
    // 渡しの段へ入る時に、残りの拍の規則を済ませ、資産を止めてカメラを放す（ゲームのカメラが、演出の姿勢から混ぜた
    // 姿勢を出す。変わり目の演出と同じ）。
    ActCues(frame, final, -1.0f);
    BossShowPlayback::Stop(frame.world, state.sequence);
    Enter(frame.boss, final, FinalBeat::Settle);
    BeginBlast(frame, final);
}

// 止めの一撃（大蛇の HP を空にした命中）：いちばん長い止まり・白黒の閃き・強い揺れ。続きの演出は逃げる段の後に切って入る。
void Finisher(Boss& boss, const FinalPhase& final) {
    if (final.finalFinisherStopFrames > 0)
        BossCinematicFx::HitStop(boss, final.finalFinisherStopFrames);
    if (final.finalFinisherMonoSeconds > 0.0f)
        BossCinematicFx::MonoFlash(boss, 1.0f, final.finalFinisherMonoSeconds);
    if (final.finalFinisherShake > 0.0f)
        BossCinematicFx::Shake(boss, final.finalFinisherShake);
}

// 島の上の戦い：大蛇の HP が空になったら（空へ逃げ始める）、逃げる段へ。大蛇が場面にいなければ、すぐ続きへ。
void StepFight(BossFrame& frame, FinalPhase& final) {
    FinalPhaseState& state = final.state;
    // 巻き付きの見せ方（カットを決め、プレイヤーを止める）。
    FinalCoilShow::Step(frame, final);
    bool any = false;
    bool defeated = false;
    const float seconds = static_cast<float>(state.frame) / FixedTick::kPerSecond;
    ComponentLookup::ForEachGame<Serpent>([&](HIKARI::ObjectView, Serpent& serpent) {
        any = true;
        // 確かめ用：戦いの始めに、プレイヤーを島の中へ寄せる。
        if (final.testFightInward > 0.0f && state.frame == 2)
            FinalPhaseStage::TestMoveInward(frame, serpent.arenaCenterX, serpent.arenaCenterZ, final.testFightInward);
        if (final.testFightWinSeconds > 0.0f && seconds >= final.testFightWinSeconds)
            SerpentArena::Empty(serpent, frame.boss.tick);
        defeated = defeated || SerpentArena::Defeated(serpent);
    });
    if (!any || defeated) {
        if (defeated)
            Finisher(frame.boss, final);
        Enter(frame.boss, final, FinalBeat::Flee);
    }
}

// 続き（雲を呼んで乗る）を始める：舞台のプレイヤーの所へ置き直し、大蛇を決まった道筋の Final.Fight の所へ戻して
// （空の高い所。切り替えはカットで隠れる）、資産を Final.Fight から流す。
void StartOutro(BossFrame& frame, FinalPhase& final) {
    FinalPhaseState& state = final.state;
    state.outro = true;
    state.skipped = false;
    state.sequenceSeen = -1.0f;
    state.sequenceStall = 0.0f;
    state.sequenceStalled = false;
    state.settleClock = 0.0f;
    state.filmValid = false;
    state.placePending = frame.player != nullptr;
    FinalPhaseStage::PlacePlayer(frame, final);
    // 入りは区間の始めで止めたので、続きは区間の終わりから流す（間にカットを置けば、止めた所と流し始めの所が
    // 別のカットになり、渡しのカメラに次のカットの画が混ざらない）。
    const FinalCueTime& fight = FinalPhaseRules::Cue(final, FinalCue::Fight);
    const float from = fight.start >= 0.0f ? fight.start + fight.length : -1.0f;
    if (from < 0.0f) {
        // 拍の時刻が分からない（資産を流せなかった）：続きの演出をせず、残りの拍を済ませて追跡戦へ。
        state.skipped = true;
        Log(frame.boss, final, "OutroSkip", "");
        ActCues(frame, final, -1.0f);
        Enter(frame.boss, final, FinalBeat::Done);
        return;
    }
    const FinalCueTime& erupt = FinalPhaseRules::Cue(final, FinalCue::Erupt);
    ComponentLookup::ForEachGame<Serpent>([&](HIKARI::ObjectView, Serpent& serpent) {
        SerpentRules::BeginScripted(frame.world, serpent, frame.boss.tick);
        if (erupt.start >= 0.0f && from >= erupt.start)
            SerpentMotion::JumpScripted(serpent, from - erupt.start);
    });
    StartShow(frame, final, from);
    // 締めの音はここ（続きの始め）から、締めの演出の終わりまで鳴らし続ける。
    if (FinalEndingRules::Enabled(frame.ending))
        FinalEndingMix::Begin(*frame.ending);
}

// 大蛇が逃げる間：プレイヤーを止め、決めた秒の後に続きを始める。
void StepFlee(BossFrame& frame, FinalPhase& final) {
    if (final.state.frame >= std::max(0, static_cast<int>(std::lround(final.finalFleeSeconds * FixedTick::kPerSecond))))
        StartOutro(frame, final);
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
    // 島の上の戦いの間だけ、ひょうたんの砲撃を目覚めた砲撃にする（毎 tick 入れ直す。戦いの外では、ふだんの砲撃）。
    // 目覚めのカットで口から炎が噴いた後も、目覚めた砲撃にしておく（口の火が、戦いへそのまま続く）。
    const bool awakened = final != nullptr && final->finalAwakenShot &&
                          (Fighting(final) || (final->state.beat == FinalBeat::Settle && final->state.awakenIgnited));
    // 第 3 段階の間（入りの演出・ひょうたんの目覚めのカット・島の上の戦い・追跡戦）は、ひょうたんを撃っても場の霧を
    // 動かさない（押しも戻しもしない）。
    const bool fogStill = final != nullptr && final->state.beat != FinalBeat::None;
    ComponentLookup::ForEachGame<GourdShot>([awakened, fogStill](HIKARI::ObjectView, GourdShot& shot) {
        GourdShotRules::SetAwakened(shot, awakened);
        GourdShotRules::SetFogStill(shot, fogStill);
    });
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
    // 体は崖から落ちて消えるので、ロックオンは外しておく（カメラが、落ちた体を追って崖の下を向かない）。島の上の戦いの
    // 間は外さない（大蛇の頭をロックオンする。BossLockTarget が的を大蛇へ向ける）。
    if (frame.player != nullptr && !Fighting(final))
        PlayerRules::ReleaseLock(*frame.player);
    FinalPhaseStage::PlacePlayer(frame, *final);
    if (state.skipRequested && Skippable(final)) {
        Skip(frame, bossObject, *final);
        return;
    }
    state.skipRequested = false;
    ++state.frame;
    switch (state.beat) {
    case FinalBeat::Begin:
        FinalPhaseStage::Choose(frame, *final, bossObject);
        StartShow(frame, *final, 0.0f);
        return;
    case FinalBeat::Show: StepShow(frame, *final); return;
    case FinalBeat::Settle:
        FadeBlastRoar(*final);
        StepBlast(frame, *final);
        if (!AllActed(*final))
            ActCues(frame, *final, -1.0f);
        if (state.frame >= std::max(0, static_cast<int>(std::lround(FinalPhaseRules::SettleSeconds(*final) *
                                                                    FixedTick::kPerSecond)))) {
            // 向き合っていた大蛇を、外周を回る動きへ戻す。
            if (state.blast)
                ComponentLookup::ForEachGame<Serpent>(
                    [&](HIKARI::ObjectView, Serpent& serpent) { SerpentArena::EndStare(serpent, frame.boss.tick); });
            Enter(frame.boss, *final, AfterSettle(*final));
        }
        return;
    case FinalBeat::Fight: StepFight(frame, *final); return;
    case FinalBeat::Flee: StepFlee(frame, *final); return;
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
    state.duckCount = 0;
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
        if (name.starts_with(kDuckPrefix)) {
            if (state.duckCount < state.duckClips.size())
                state.duckClips[state.duckCount++] = clips[k];
            continue;
        }
        if (name == kMusicOutCueName) {
            if (state.musicOutSeconds < 0.0f) {
                state.musicOutSeconds = clips[k].startSeconds;
                state.musicOutLength = std::max(0.0f, clips[k].durationSeconds);
            }
            continue;
        }
        if (name == kMusicCueName) {
            if (state.musicSeconds < 0.0f)
                state.musicSeconds = clips[k].startSeconds;
            continue;
        }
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
    case FinalBeat::Fight: return "Fight";
    case FinalBeat::Flee: return "Flee";
    case FinalBeat::Done: return "Done";
    }
    return "Unknown";
}

} // namespace Project_TD2_2
