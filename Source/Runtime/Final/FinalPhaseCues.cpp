#include "FinalPhaseCues.h"
#include "../Common/GameSound.h"

#include <algorithm>

#include "../Boss/BossShowPlayback.h"
#include "../BossBody/BossCinematicFx.h"
#include "../Common/ComponentLookup.h"
#include "../Common/GameLog.h"
#include "../Common/VectorMath.h"
#include "../Gourd/GourdComponent.h"
#include "../Gourd/GourdRules.h"
#include "../Gourd/GourdShotComponent.h"
#include "../Gourd/GourdShotVisuals.h"
#include "../Mount/CloudMountComponent.h"
#include "../Mount/CloudMountSystem.h"
#include "FinalPhaseRules.h"
#include "SerpentPath.h"
#include "SerpentRules.h"

namespace Project_TD2_2::FinalPhaseCues {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;

// ひょうたんが無い時の、最後の一発の出る所（プレイヤーの体の中心からの高さ m）。
constexpr float kShotFallbackRise = 0.5f;

void LogCue(const BossFrame& frame, const FinalPhase& final, FinalCue cue, const char* extra) {
    GameLog::InfoBounded<256>("Boss", "FinalCue tick=%llu cue=%s t=%.3f skipped=%d %s",
                              static_cast<unsigned long long>(frame.boss.tick), FinalPhaseRules::CueName(cue),
                              static_cast<double>(final.state.ruleSeconds), static_cast<int>(final.state.skipped),
                              extra);
}

// 最後の一発：ひょうたんの口からボスの胸へ（見た目だけ。当たりは数えない）。砲口の火花を出す。
void Shoot(const BossFrame& frame, FinalPhase& final) {
    FinalPhaseState& state = final.state;
    state.shotFired = true;
    state.shotSeconds = state.ruleSeconds;
    state.shotTo = FinalPhaseRules::StageToWorld(final, {0.0f, final.finalShotChestHeight, 0.0f});
    state.shotFrom = VectorMath::Add(frame.playerCenter, Vec3{0.0f, kShotFallbackRise, 0.0f});
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView object, Gourd& gourd) {
        state.shotFrom = GourdRules::GetMouthPosition(gourd);
        GourdShot* shot = ComponentLookup::GameOnObject<GourdShot>(object);
        if (shot == nullptr || state.skipped)
            return;
        const Vec3 direction =
            VectorMath::Normalize(VectorMath::Difference(state.shotTo, state.shotFrom), Vec3{0.0f, 0.0f, 1.0f});
        GourdShotVisuals::QueueBurst(*shot, GourdBurstKind::Muzzle, false, state.shotFrom, direction, 1.0f);
    });
}

// 当たり：ボスの胸に当たりの火花を出す（見た目だけ）。
void Hit(const FinalPhase& final) {
    const FinalPhaseState& state = final.state;
    if (state.skipped)
        return;
    const Vec3 direction =
        VectorMath::Normalize(VectorMath::Difference(state.shotFrom, state.shotTo), Vec3{0.0f, 0.0f, -1.0f});
    ComponentLookup::ForEachGame<GourdShot>([&](HIKARI::ObjectView, GourdShot& shot) {
        GourdShotVisuals::QueueBurst(shot, GourdBurstKind::Impact, false, state.shotTo, direction, 1.0f);
    });
}

// 雲が出て来る（飛んで来る・ひょうたんから注ぎ出す）長さ：資産の Final.Summon から Final.Mount まで（流す速さで割る）。
// 無ければ項目の値。
float SummonSeconds(const FinalPhase& final) {
    if (final.state.skipped)
        return 0.0f;
    const FinalCueTime& summon = FinalPhaseRules::Cue(final, FinalCue::Summon);
    const FinalCueTime& mount = FinalPhaseRules::Cue(final, FinalCue::Mount);
    if (summon.start >= 0.0f && mount.start > summon.start)
        return (mount.start - summon.start) / BossShowPlayback::ClampRate(final.finalPlaybackRate);
    return final.finalSummonFallbackSeconds;
}

// 追跡戦へ入る時に、大蛇の決まった道筋を一度に進める秒：飛ばした時だけ、資産の Final.Erupt から Final.Settle まで
// （資産を読む前に飛ばした時は表の終わりまで）。最後まで流した時は −1（今の姿のまま続ける）。
float JumpSeconds(const FinalPhase& final, const Serpent& serpent) {
    if (!final.state.skipped)
        return -1.0f;
    const FinalCueTime& erupt = FinalPhaseRules::Cue(final, FinalCue::Erupt);
    const FinalCueTime& settle = FinalPhaseRules::Cue(final, FinalCue::Settle);
    if (erupt.start >= 0.0f && settle.start >= erupt.start)
        return settle.start - erupt.start;
    return SerpentPath::EndSeconds(serpent);
}

// 島の上の戦いへ入る時に、大蛇の決まった道筋を一度に進める秒：飛ばした時だけ、資産の Final.Erupt から Final.Fight
// まで（資産を読む前に飛ばした時は表の終わりまで）。最後まで流した時は −1（今の姿のまま続ける）。
float FightJumpSeconds(const FinalPhase& final, const Serpent& serpent) {
    if (!final.state.skipped)
        return -1.0f;
    const FinalCueTime& erupt = FinalPhaseRules::Cue(final, FinalCue::Erupt);
    const FinalCueTime& fight = FinalPhaseRules::Cue(final, FinalCue::Fight);
    if (erupt.start >= 0.0f && fight.start >= erupt.start)
        return fight.start - erupt.start;
    return SerpentPath::EndSeconds(serpent);
}

// 雲が飛んで来る道（足元から見た位置）：前＝舞台の外向き（崖の先。大蛇の飛び去った方）の高い空から、足元の手前で
// 回り込んで滑り込む。
CloudScriptPath CloudPath(const FinalPhase& final) {
    const Vec3 forward = FinalPhaseRules::StageDirection(final, {0.0f, 0.0f, -1.0f});
    const Vec3 right = VectorMath::Normalize(VectorMath::Cross(forward, {0.0f, 1.0f, 0.0f}), {-1.0f, 0.0f, 0.0f});
    const auto at = [&](float ahead, float side, float height) {
        return VectorMath::Add(VectorMath::Add(VectorMath::Scale(forward, ahead), VectorMath::Scale(right, side)),
                               Vec3{0.0f, height, 0.0f});
    };
    return {at(final.finalCloudFromAhead, final.finalCloudFromSide, final.finalCloudFromHeight),
            at(final.finalCloudBendAhead, final.finalCloudBendSide, final.finalCloudBendHeight), final.finalCloudAmount,
            final.finalCloudTrail};
}

template <class Callback>
void WithSerpent(Callback&& callback) {
    ComponentLookup::ForEachGame<Serpent>([&](HIKARI::ObjectView, Serpent& serpent) { callback(serpent); });
}

// 筋斗雲に乗せる。乗せられない状態（プレイヤーが通常の状態でない）なら false（次の tick にまた試す）。
bool Mount(BossFrame& frame, FinalPhase& final) {
    FinalPhaseState& state = final.state;
    const CloudScriptResult result = CloudMountSystem::ScriptMount(
        frame.world, frame.playerObject, final.finalMountLift, final.finalMountLiftSeconds, frame.boss.tick);
    if (result == CloudScriptResult::Retry)
        return false;
    state.mounted = result == CloudScriptResult::Done;
    if (result == CloudScriptResult::Missing)
        GameLog::WarnBounded<160>("Boss", "[FinalPhase] プレイヤーに筋斗雲（CloudMount）がありません。雲に乗せません");
    return true;
}

} // namespace

bool Act(BossFrame& frame, FinalPhase& final, FinalCue cue) {
    FinalPhaseState& state = final.state;
    switch (cue) {
    case FinalCue::Shot: Shoot(frame, final); break;
    case FinalCue::Impact:
        // 当たった所から刀の火を消す（体が消える Final.Gone を待たない）。
        frame.boss.bladeQuenched = true;
        Hit(final);
        // 撃たれて鎧が崩れる（飛ばした時は、まとめて済ませるので鳴らさない）。
        if (!final.state.skipped)
            GameSound::PlayAt(Se::BossArmorFall, {frame.boss.ground.x, frame.boss.ground.y, frame.boss.ground.z});
        break;
    case FinalCue::Tip: {
        const FinalCueTime& tip = FinalPhaseRules::Cue(final, FinalCue::Tip);
        state.falling = true;
        state.fallStart = tip.start >= 0.0f ? tip.start : state.ruleSeconds;
        break;
    }
    case FinalCue::Gone: frame.boss.bodyGone = true; break;
    case FinalCue::Erupt:
        WithSerpent([&](Serpent& serpent) { SerpentRules::BeginScripted(frame.world, serpent, frame.boss.tick); });
        break;
    case FinalCue::Roar:
        WithSerpent([&](Serpent& serpent) {
            SerpentRules::Roar(serpent, frame.boss.tick);
            if (!final.state.skipped) {
                const auto& head = serpent.state.headPosition;
                GameSound::PlayAt(Se::BossRoar, {head.x, head.y, head.z});
            }
        });
        break;
    case FinalCue::Glare:
        // 飛ばした時は、にらまない（すぐ戦いになる）。
        if (!final.state.skipped)
            WithSerpent([&](Serpent& serpent) { SerpentRules::Glare(serpent, frame.boss.tick); });
        break;
    case FinalCue::Bolt:
        // 飛ばした時は、残りの拍をまとめて済ませるので落とさない。
        if (!final.state.skipped) {
            WithSerpent([&](Serpent& serpent) { SerpentRules::ShowBolt(serpent, frame.boss.tick); });
            // 落ちた瞬間に画面を揺らす（1 度目＝吠えた時の雷は、カメラのキーに揺れが入っている）。
            if (final.finalBoltShake > 0.0f)
                BossCinematicFx::Shake(frame.boss, final.finalBoltShake);
        }
        break;
    case FinalCue::Fight:
        WithSerpent([&](Serpent& serpent) {
            SerpentRules::BeginArena(frame.world, serpent, frame.boss.tick, FightJumpSeconds(final, serpent));
        });
        break;
    case FinalCue::Summon: {
        const CloudScriptPath path = CloudPath(final);
        state.cloudSummoned =
            CloudMountSystem::ScriptSummon(frame.world, frame.playerObject, SummonSeconds(final),
                                           final.finalSummonPour && !state.skipped, frame.boss.tick, &path);
        break;
    }
    case FinalCue::Mount:
        if (!Mount(frame, final))
            return false;
        break;
    case FinalCue::Settle:
        WithSerpent([&](Serpent& serpent) {
            SerpentRules::BeginChase(frame.world, serpent, frame.boss.tick, JumpSeconds(final, serpent));
        });
        break;
    default: break;
    }
    LogCue(frame, final, cue, "");
    return true;
}

} // namespace Project_TD2_2::FinalPhaseCues
