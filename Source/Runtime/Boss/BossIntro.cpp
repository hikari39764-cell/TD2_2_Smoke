#include "BossIntro.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "HIKARI/Project/SequenceView.h"
#include "BossMath.h"
#include "BossShowPlayback.h"
#include "../Audio/MusicFadeOut.h"
#include "../Audio/ShowSoundDuck.h"
#include "../Final/FinalEndingMix.h"
#include "../Common/FixedTick.h"
#include "../Common/GameLog.h"

namespace Project_TD2_2 {
namespace {

using namespace BossMath;

// 戦いの流れ（Flow）がボスを止めるより先に 1 tick 目が来ても、すぐには始めない。止められないまま、この tick を
// 過ぎたら（Flow の無い場面）始める。
constexpr uint64_t kHoldGraceTicks = 3;

const char* PhaseName(BossIntroPhase phase) {
    switch (phase) {
    case BossIntroPhase::Scattered: return "Scattered";
    case BossIntroPhase::Show: return "Show";
    case BossIntroPhase::Settle: return "Settle";
    case BossIntroPhase::Done: return "Done";
    }
    return "Unknown";
}

void Enter(const Boss& boss, BossIntro& intro, BossIntroPhase phase) {
    intro.state.phase = phase;
    intro.state.frame = 0;
    intro.state.started = true;
    GameLog::InfoBounded<128>("Boss", "Intro tick=%llu phase=%s frames=%d", static_cast<unsigned long long>(boss.tick),
                              PhaseName(phase), BossIntroRules::PhaseFrames(intro, phase));
}

// 飛ばす：組み上がった待機の構えへ一度に進む（途中の状態で止まらない）。演出の資産も止める。
void Skip(HIKARI::WorldView& world, const Boss& boss, BossIntro& intro) {
    BossIntroState& state = intro.state;
    GameLog::InfoBounded<128>("Boss", "Intro skip tick=%llu from=%s", static_cast<unsigned long long>(boss.tick),
                              PhaseName(state.phase));
    state.skipped = true;
    BossShowPlayback::Stop(world, state.sequence);
    Enter(boss, intro, BossIntroPhase::Done);
}

// 演技を始める：演出の資産を流し（時計はその資産の時刻）、イベント区間を読む。断られたら、登場をやめて構えて立つ。
void StartShow(HIKARI::WorldView& world, const Boss& boss, BossIntro& intro) {
    BossIntroState& state = intro.state;
    state.sequence = {};
    const HIKARI::GameProjectSequencePlayOptions options = BossShowPlayback::PlayOptions(intro.introPlaybackRate);
    if (!!intro.introSequence.IsSet())
        state.sequence = world.GetSequence().Play(std::string_view(intro.introSequence.guid), options);
    HIKARI::GameProjectSequencePlaybackSnapshot snapshot{};
    if (!state.sequence.IsValid() || !world.GetSequence().GetSnapshot(state.sequence, snapshot)) {
        GameLog::WarnBounded<160>("Boss", "[BossIntro] 演出の資産を流せません（%s）。登場をしません",
                                  !intro.introSequence.IsSet() ? "空" : intro.introSequence.guid);
        Enter(boss, intro, BossIntroPhase::Done);
        return;
    }
    state.showTicks = BossShowPlayback::ShowTicks(snapshot.durationSeconds, options.playbackRate);
    Enter(boss, intro, BossIntroPhase::Show);
    BossIntroRules::ReadCues(world, state.sequence, state);
    GameLog::InfoBounded<128>("Boss", "IntroSequence handle=%llu cues=%d seconds=%.2f",
                              static_cast<unsigned long long>(state.sequence.value), state.cueCount,
                              static_cast<double>(snapshot.durationSeconds));
}

} // namespace

bool BossIntroRules::BarShown(const BossIntro* intro) {
    // HP の条は、演技が済んでから（戦いの体に替わった時から）出す。
    return !Cinematic(intro) || intro->state.phase == BossIntroPhase::Settle;
}

int BossIntroRules::PhaseFrames(const BossIntro& intro, BossIntroPhase phase) {
    switch (phase) {
    case BossIntroPhase::Show: return std::max(1, intro.state.showTicks);
    case BossIntroPhase::Settle:
        return std::max(0, static_cast<int>(std::lround(intro.introSettleSeconds * FixedTick::kPerSecond)));
    default: return 0;
    }
}

HIKARI::GameProjectTransform BossIntroRules::StageTransform(const Boss& boss, const BossIntro& intro) {
    return BossShowPlayback::StageTransform(boss, intro.state.origin, intro.state.yaw);
}

HIKARI::GameProjectTransform BossIntroRules::GroundTransform(const BossIntro& intro) {
    HIKARI::GameProjectTransform transform{};
    transform.position = intro.state.origin;
    transform.rotation = YawRotation(intro.state.yaw);
    transform.scale = {1.0f, 1.0f, 1.0f};
    return transform;
}

void BossIntroRules::Begin(const Boss& boss, BossIntro& intro, bool seen) {
    BossIntroState& state = intro.state;
    state = {};
    state.origin = boss.ground;
    state.yaw = boss.yaw;
    state.cues.assign(HIKARI::kGameProjectSequenceMaximumEventClips, {});
    // 確かめ用に技を直に出す時（testMove・testSequence）は、登場をしない。
    const bool testing = !boss.testMove.empty() || boss.testSequence;
    const bool skip = seen && intro.introOncePerPlay;
    state.phase = intro.introEnabled && !testing && !skip ? BossIntroPhase::Scattered : BossIntroPhase::Done;
}

void BossIntroRules::Cancel(BossIntro& intro) { intro.state.phase = BossIntroPhase::Done; }

void BossIntroRules::ReadCues(HIKARI::WorldView& world, HIKARI::GameProjectSequencePlaybackHandle handle,
                              BossIntroState& state) {
    std::array<HIKARI::GameProjectSequenceEventClip, HIKARI::kGameProjectSequenceMaximumEventClips> clips{};
    const uint32_t total = world.GetSequence().GetEventClips(handle, clips.data(), static_cast<uint32_t>(clips.size()));
    if (state.cues.size() < clips.size())
        state.cues.assign(clips.size(), {});
    const size_t count = std::min({static_cast<size_t>(total), clips.size(), state.cues.size()});
    for (size_t k = 0; k < count; ++k)
        state.cues[k] = {clips[k]};
    state.cueCount = static_cast<int>(count);
    state.cueRolesRead = false;
}

void BossIntroRules::Face(Boss& boss, BossIntro& intro, HIKARI::GameProjectFloat3 playerPosition) {
    BossIntroState& state = intro.state;
    if (state.phase != BossIntroPhase::Scattered || state.faced)
        return;
    state.faced = true;
    const float x = playerPosition.x - state.origin.x, z = playerPosition.z - state.origin.z;
    constexpr float kMin = BossShowPlayback::kFaceMinDistance;
    if (x * x + z * z < kMin * kMin)
        return;
    state.yaw = std::atan2(x, z);
    boss.yaw = state.yaw;
}

void BossIntroRules::Step(HIKARI::WorldView& world, const Boss& boss, BossIntro& intro) {
    BossIntroState& state = intro.state;
    if (state.phase == BossIntroPhase::Done)
        return;
    // 飛ばす（演出の間だけ。押されたのは描画のフレームなので、次の tick に進める）。
    if (state.skipRequested && Cinematic(&intro)) {
        state.skipRequested = false;
        Skip(world, boss, intro);
        return;
    }
    switch (state.phase) {
    case BossIntroPhase::Scattered:
        if (intro.introTestStartFrames >= 0) {
            if (boss.tick >= static_cast<uint64_t>(intro.introTestStartFrames))
                StartShow(world, boss, intro);
            return;
        }
        if (boss.held)
            state.heldSeen = true;
        else if (state.heldSeen || boss.tick > kHoldGraceTicks)
            StartShow(world, boss, intro);
        return;
    case BossIntroPhase::Show: {
        // 演出の資産が終わりに着く少し手前で（見落とした時は、長さの tick が尽きたら）、戦いの体に替えて一息の段へ。
        HIKARI::GameProjectSequencePlaybackSnapshot snapshot{};
        const bool ended =
            !world.GetSequence().GetSnapshot(state.sequence, snapshot) || BossShowPlayback::ReachedEnd(snapshot);
        if (++state.frame >= PhaseFrames(intro, BossIntroPhase::Show) || ended) {
            // 一息の段へ入る時に、演出の資産を止めてカメラを放す：資産は、流れ終わって待っている間も、最後のカットの
            // カメラを握ったままでいる。放すと、ゲームのカメラが出している「演出の姿勢からゲームのカメラへ混ぜた姿勢」
            // （BossIntroCamera）が画に出る。演出の灯は資産が元へ戻すので、役者が出ている間は BossIntroActor が保つ。
            BossShowPlayback::Stop(world, state.sequence);
            Enter(boss, intro, BossIntroPhase::Settle);
        }
        return;
    }
    default: break;
    }
    if (++state.frame < PhaseFrames(intro, state.phase))
        return;
    // 構えに収まった：演出の資産がまだ流れていれば止める（戦いの間にカメラを取らない）。
    BossShowPlayback::Stop(world, state.sequence);
    Enter(boss, intro, BossIntroPhase::Done);
}

void BossIntro::OnDestroy() {
    ShowSoundDuck::Release();
    // 締めの演出で曲を消している途中に場面を離れた時、曲の系統の音量を下げたままにしない。
    MusicFadeOut::Release();
    FinalEndingMix::Release();
}

} // namespace Project_TD2_2
