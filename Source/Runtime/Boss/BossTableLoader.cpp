#include "BossTableLoader.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "HIKARI/Project/ProjectDataView.h"
#include "BossFrame.h"
#include "../Common/GameLog.h"

namespace Project_TD2_2 {
namespace {

class TextSink final : public HIKARI::IProjectDataTextSink {
public:
    void Receive(const HIKARI::ProjectDataReadResult& result, std::string_view utf8Text) override {
        ok = result.Succeeded();
        text.assign(utf8Text.data(), utf8Text.size());
    }
    bool ok = false;
    std::string text;
};

BossTiming TimingOf(const Boss& boss) {
    BossTiming timing;
    timing.swingFrames = boss.swingFrames;
    timing.gapSmallFrames = boss.gapSmallFrames;
    timing.gapMediumFrames = boss.gapMediumFrames;
    timing.gapLargeFrames = boss.gapLargeFrames;
    timing.followFrames = boss.followFrames;
    timing.feintFrames = boss.feintFrames;
    timing.kamaeFrames = boss.kamaeFrames;
    timing.raiseFrames = boss.raiseFrames;
    timing.swingInFrames = boss.swingInFrames;
    timing.damageBase = boss.damageBase;
    timing.damagePerFrame = boss.damagePerFrame;
    return timing;
}

void LogMoves(const Boss& boss) {
    const auto& moves = boss.table.GetMoves();
    for (size_t i = 0; i < moves.size(); ++i) {
        const BossMove& move = moves[i];
        std::string segments, strikes;
        for (const auto& segment : move.segments)
            segments += std::to_string(segment.length) + (segment.hit ? "h" : "") + (segment.feint ? "f" : "") + "/";
        for (const auto& strike : move.strikes) {
            char text[96]{};
            std::snprintf(text, sizeof(text), "[d%d s%.2f v%.2f h%.0f st%.2f %s r%d]", strike.damage,
                          static_cast<double>(strike.size), static_cast<double>(strike.speed),
                          static_cast<double>(strike.homing), static_cast<double>(strike.step),
                          strike.blow ? "blow" : "flinch", strike.reference);
            strikes += text;
        }
        std::string extras;
        for (const int extra : move.windupExtras)
            extras += (extras.empty() ? "" : "/") + std::to_string(extra);
        // 残す火：形[:一撃]〔@フェーズ〕/幅/秒 を , で並べる（1 つで一撃・フェーズの限りが無ければ
        // line/1.50/25.00 の形）。
        std::string burns;
        for (int k = 0; k < move.burnMarkCount; ++k) {
            const BossBurnMark& mark = move.burnMarks[static_cast<size_t>(k)];
            char values[48]{};
            std::snprintf(values, sizeof(values), "/%.2f/%.2f", static_cast<double>(mark.width),
                          static_cast<double>(mark.seconds));
            burns += std::string(k > 0 ? "," : "") + BossMoveTable::BurnKey(mark.shape) +
                     (mark.strike > 0 ? ":" + std::to_string(mark.strike) : "") +
                     (mark.minPhase > 1 ? "@" + std::to_string(mark.minPhase) : "") + values;
        }
        GameLog::InfoBounded<1024>(
            "Boss",
            "Move index=%zu name=%s type=%s executable=%d pre=%d act=%d post=%d segments=%s damage=%d "
            "auto=%d size=%.2f speed=%.2f homing=%.1f step=%.2f burn=%s trackStop=%d windup=%s "
            "breakHits=%d strikes=%s",
            i, move.name.c_str(), BossMoveTable::TypeKey(move.type), static_cast<int>(move.executable), move.pre,
            move.act, move.post, segments.c_str(), move.damage, static_cast<int>(move.damageAuto),
            static_cast<double>(move.size), static_cast<double>(move.speed), static_cast<double>(move.homing),
            static_cast<double>(move.step), burns.empty() ? "none" : burns.c_str(), move.trackStopFrames,
            extras.empty() ? "-" : extras.c_str(), move.breakHits, strikes.c_str());
    }
}

// 上限（aimTwistMax）を超える角度がある斬りは、ねじらない（BossMoveExecutor::StepAimTwist）。どの斬りかを知らせる。
void WarnAimOverLimit(const Boss& boss, const BossMoveTable& table, std::vector<std::string>& warnings) {
    for (const BossMove& move : table.GetMoves()) {
        for (size_t k = 0; k < move.strikes.size(); ++k) {
            float widest = 0.0f;
            for (const BossAimSample& sample : move.strikes[k].aim.samples)
                widest = std::max(widest, std::abs(sample.degrees));
            if (widest > boss.aimTwistMax) {
                char text[64]{};
                std::snprintf(text, sizeof(text), "%.0f 度", static_cast<double>(widest));
                warnings.push_back("狙いのずれ：技「" + move.name + "」の " + std::to_string(k + 1) + " 刀目は " +
                                   text + " ねじる所があり、上限（aimTwistMax）を超える距離ではねじりません");
            }
        }
    }
}

} // namespace

void BossTableLoader::Load(HIKARI::WorldView& world, Boss& boss) {
    TextSink types, moves, clips, segments, aim, rootMotion;
    world.GetProjectData().ReadText(boss.typesPath, types);
    world.GetProjectData().ReadText(boss.movesPath, moves);
    if (!boss.clipsPath.empty())
        world.GetProjectData().ReadText(boss.clipsPath, clips);
    if (!boss.segmentsPath.empty())
        world.GetProjectData().ReadText(boss.segmentsPath, segments);
    if (!boss.aimOffsetsPath.empty())
        world.GetProjectData().ReadText(boss.aimOffsetsPath, aim);
    if (!boss.rootMotionPath.empty())
        world.GetProjectData().ReadText(boss.rootMotionPath, rootMotion);
    if (!types.ok || !moves.ok) {
        if (!boss.tableLoaded) {
            GameLog::WarnBounded<256>("Boss", "技の表が読めません（Data/%s、Data/%s）", boss.movesPath.c_str(),
                                      boss.typesPath.c_str());
            boss.tableLoaded = true;
        }
        return;
    }
    if (types.text == boss.loaded.types && moves.text == boss.loaded.moves &&
        (!clips.ok || clips.text == boss.loaded.clips) && (!segments.ok || segments.text == boss.loaded.segments) &&
        (!aim.ok || aim.text == boss.loaded.aim) && (!rootMotion.ok || rootMotion.text == boss.loaded.rootMotion))
        return;
    std::vector<std::string> warnings;
    BossMoveTable table;
    table.LoadTypes(types.text, warnings);
    table.LoadMoves(moves.text, TimingOf(boss), warnings);
    // モーションの技の区切り：アニメーションの列がある技の長さを、クリップの長さと区間の表で決め直す。
    table.ApplyClips(clips.ok ? std::string_view(clips.text) : std::string_view{},
                     segments.ok ? std::string_view(segments.text) : std::string_view{}, warnings);
    // 狙いのずれ：区間の表で決め直した一撃に、斬り × 距離の角度を入れる。
    if (aim.ok)
        table.ApplyAim(aim.text, warnings);
    // クリップの水平の動き：貫通の型が、駆ける速さの曲線と向きに使う。
    table.ApplyRootMotion(rootMotion.ok ? std::string_view(rootMotion.text) : std::string_view{}, warnings);
    WarnAimOverLimit(boss, table, warnings);
    boss.table = std::move(table);
    boss.loaded.types = types.text;
    boss.loaded.moves = moves.text;
    boss.loaded.clips = clips.ok ? clips.text : std::string{};
    boss.loaded.segments = segments.ok ? segments.text : std::string{};
    boss.loaded.aim = aim.ok ? aim.text : std::string{};
    boss.loaded.rootMotion = rootMotion.ok ? rootMotion.text : std::string{};
    // 刀の動きの指紋は、クリップの刀を読んだ後に表と比べ直す（BossAnimBody::CheckAimFingerprints）。
    boss.clipSwords.aimChecked = false;
    boss.tableLoaded = true;
    // 行が変わったので、行動ツリーの節と表の突き合わせ（節の無い始動技・表に無い名前）をやり直す。
    boss.brain.scoredRows = 0;
    boss.brain.coverageChecked = false;
    boss.brain.unknownCount = 0;
    // 咎められた回数は行の番号で数えているので、行が変わったら数え直す。
    boss.watch.punished = {};
    for (const auto& warning : warnings)
        BossLog::Warn(warning.c_str());
    GameLog::InfoBounded<160>("Boss", "TableLoaded tick=%llu moves=%zu warnings=%zu",
                              static_cast<unsigned long long>(boss.tick), boss.table.GetMoves().size(),
                              warnings.size());
    LogMoves(boss);
}

} // namespace Project_TD2_2
