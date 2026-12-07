#include <algorithm>
#include <cstdlib>
#include <optional>

#include "BossMoveTable.h"
#include "BossCsv.h"
#include "BossMoveTableParse.h"

namespace Project_TD2_2 {
namespace {
using namespace BossCsv;
using BossMoveTableParse::DirectionOf;

// 見出しの列（最初に text で始まる列。無ければ -1）。
int ColumnOf(const Row& header, std::string_view text) {
    for (size_t c = 0; c < header.size(); ++c) {
        if (StartsWith(Trim(header[c]), text))
            return static_cast<int>(c);
    }
    return -1;
}

std::string CellOf(const Row& row, int column) {
    return column >= 0 && static_cast<size_t>(column) < row.size() ? Trim(row[static_cast<size_t>(column)])
                                                                   : std::string{};
}

// 区間の表の「向き」の列にこう書いた行は、当たりを出さない区間（溜めの構えへ刀を動かす所など）。
// 当たりも剣気も出さず、技の時間（前隙の終わり・攻撃中の長さ）だけを決める。
constexpr std::string_view kNoHitDirection = "なし";

// 区間の表の 1 行（当たり 1 回。hit が false なら当たりを出さない区間）。
struct ClipHit {
    int start = 0;
    int end = 0;
    std::optional<BossStrikeDirection> direction;
    bool hit = true;
};

std::vector<std::pair<std::string, int>> ReadClipLengths(std::string_view clipsCsv) {
    std::vector<std::pair<std::string, int>> lengths;
    const auto clipRows = ParseCsv(clipsCsv);
    if (!clipRows.empty()) {
        const int name = ColumnOf(clipRows[0], "クリップ");
        int frames = -1;
        for (size_t c = 0; c < clipRows[0].size() && frames < 0; ++c) {
            const std::string header = Trim(clipRows[0][c]);
            if (StartsWith(header, "長さ") && Contains(header, "F"))
                frames = static_cast<int>(c);
        }
        for (size_t r = 1; r < clipRows.size() && name >= 0 && frames >= 0; ++r) {
            const auto value = NumberOf(CellOf(clipRows[r], frames));
            if (!CellOf(clipRows[r], name).empty() && value && *value > 0.0)
                lengths.emplace_back(CellOf(clipRows[r], name), RoundHalfUp(*value));
        }
    }
    return lengths;
}

std::vector<std::pair<std::string, ClipHit>> ReadClipHits(std::string_view segmentsCsv,
                                                          std::vector<std::string>& warnings) {
    std::vector<std::pair<std::string, ClipHit>> hits;
    const auto segmentRows = ParseCsv(segmentsCsv);
    if (!segmentRows.empty()) {
        int name = ColumnOf(segmentRows[0], "技");
        if (name < 0)
            name = ColumnOf(segmentRows[0], "ボス行動");
        const int start = ColumnOf(segmentRows[0], "当たりの始め");
        const int end = ColumnOf(segmentRows[0], "当たりの終わり");
        const int direction = ColumnOf(segmentRows[0], "向き");
        for (size_t r = 1; r < segmentRows.size() && name >= 0 && start >= 0 && end >= 0; ++r) {
            const std::string move = CellOf(segmentRows[r], name);
            const auto a = NumberOf(CellOf(segmentRows[r], start));
            const auto b = NumberOf(CellOf(segmentRows[r], end));
            if (move.empty())
                continue;
            if (!a || !b || *b <= *a) {
                warnings.push_back("区間の表：技「" + move +
                                   "」の当たりの始め・終わり F が読めません（終わりは始めより後）");
                continue;
            }
            const std::string directionText = CellOf(segmentRows[r], direction);
            const bool noHit = directionText == kNoHitDirection;
            ClipHit hit{RoundHalfUp(*a), RoundHalfUp(*b), noHit ? std::nullopt : DirectionOf(directionText), !noHit};
            hits.emplace_back(move, hit);
        }
    }
    return hits;
}

} // namespace

void BossMoveTable::ApplyClips(std::string_view clipsCsv, std::string_view segmentsCsv,
                               std::vector<std::string>& warnings) {
    const auto lengths = ReadClipLengths(clipsCsv);
    const auto hits = ReadClipHits(segmentsCsv, warnings);
    for (BossMove& move : moves_) {
        if (move.clip.empty())
            continue;
        int clipFrames = 0;
        for (const auto& [clip, frames] : lengths) {
            if (clip == move.clip)
                clipFrames = frames;
        }
        if (clipFrames <= 0) {
            warnings.push_back(
                "技「" + move.name + "」のクリップ「" + move.clip +
                "」の長さがクリップの長さの表にありません（Tools/BossAnim/export_clip_lengths.ps1 を流す）");
            continue;
        }
        std::vector<ClipHit> own;
        for (const auto& [name, hit] : hits) {
            if (name == move.name)
                own.push_back(hit);
        }
        // 当たりの無い技（移動など）はクリップを流すだけで、長さは表のまま。
        if (own.empty())
            continue;
        std::sort(own.begin(), own.end(), [](const ClipHit& a, const ClipHit& b) { return a.start < b.start; });
        bool valid = own.front().start >= 1 && own.back().end <= clipFrames &&
                     std::any_of(own.begin(), own.end(), [](const ClipHit& hit) { return hit.hit; });
        for (size_t k = 1; k < own.size(); ++k)
            valid = valid && own[k].start >= own[k - 1].end;
        if (!valid) {
            warnings.push_back("区間の表：技「" + move.name + "」の当たりが重なっているか、クリップ「" + move.clip +
                               "」（" + std::to_string(clipFrames) + " F）の外にあるか、当たりが 1 つもありません。" +
                               "表の長さのままにします");
            continue;
        }
        // 一撃ぶんの値は表の一撃を写し、向きだけ区間の表で替える。当たりを出さない区間は一撃に数えない
        // （刀の番号は当たりの区間だけで 0, 1, …。当たりを出さない区間と間は、次の当たりの番号を持つ）。
        const std::vector<BossStrikeData> base = move.strikes;
        move.strikes.clear();
        move.segments.clear();
        size_t strikes = 0;
        for (size_t k = 0; k < own.size(); ++k) {
            if (k > 0 && own[k].start > own[k - 1].end)
                move.segments.push_back({own[k].start - own[k - 1].end, false, static_cast<int>(strikes)});
            move.segments.push_back({own[k].end - own[k].start, own[k].hit, static_cast<int>(strikes)});
            if (!own[k].hit)
                continue;
            BossStrikeData strike = base.empty() ? BossStrikeData{} : base[std::min(strikes, base.size() - 1)];
            if (own[k].direction)
                strike.direction = *own[k].direction;
            move.strikes.push_back(strike);
            ++strikes;
        }
        move.pre = own.front().start;
        move.act = 0;
        for (const BossSegment& segment : move.segments)
            move.act += segment.length;
        move.post = clipFrames - own.back().end;
        move.clipFrames = clipFrames;
        if (move.timingWritten)
            warnings.push_back("技「" + move.name +
                               "」はクリップと区間の表で長さが決まるので、技の表の前隙 F・攻撃中 F・" +
                               "後隙 F は効きません（空にする）");
    }
}

void BossMoveTable::ApplyAim(std::string_view csv, std::vector<std::string>& warnings) {
    const auto rows = ParseCsv(csv);
    if (rows.empty())
        return;
    const Row& header = rows[0];
    const int name = ColumnOf(header, "技");
    const int strike = ColumnOf(header, "斬り");
    const int distance = ColumnOf(header, "距離");
    const int degrees = ColumnOf(header, "狙いのずれ");
    const int start = ColumnOf(header, "当たりの始め");
    const int end = ColumnOf(header, "当たりの終わり");
    // 「クリップ」は「クリップの長さ」より前の列（ColumnOf は見出しの始まりで探すので、先にある方に合う）。
    const int clip = ColumnOf(header, "クリップ");
    const int clipFrames = ColumnOf(header, "クリップの長さ");
    const int fingerprint = ColumnOf(header, "指紋");
    if (name < 0 || strike < 0 || distance < 0 || degrees < 0) {
        warnings.push_back("狙いのずれの表：見出し（技・斬り・距離・狙いのずれ）が読めません");
        return;
    }
    std::vector<std::string> unknown;
    for (size_t r = 1; r < rows.size(); ++r) {
        const std::string moveName = CellOf(rows[r], name);
        if (moveName.empty())
            continue;
        const int index = Find(moveName);
        const auto k = NumberOf(CellOf(rows[r], strike));
        const auto d = NumberOf(CellOf(rows[r], distance));
        const auto a = NumberOf(CellOf(rows[r], degrees));
        if (index < 0 || !k || *k < 1.0 ||
            static_cast<size_t>(*k) > moves_[static_cast<size_t>(index)].strikes.size() || !d || !a) {
            if (std::find(unknown.begin(), unknown.end(), moveName) == unknown.end()) {
                unknown.push_back(moveName);
                warnings.push_back("狙いのずれの表：技「" + moveName +
                                   "」の行が技の表と合いません（技の名前・斬りの番号・距離・角度）");
            }
            continue;
        }
        BossStrikeAim& aim = moves_[static_cast<size_t>(index)].strikes[static_cast<size_t>(*k) - 1].aim;
        aim.samples.push_back({static_cast<float>(*d), static_cast<float>(*a)});
        aim.clip = CellOf(rows[r], clip);
        aim.clipFrames = RoundHalfUp(NumberOf(CellOf(rows[r], clipFrames)).value_or(0.0));
        aim.start = RoundHalfUp(NumberOf(CellOf(rows[r], start)).value_or(0.0));
        aim.end = RoundHalfUp(NumberOf(CellOf(rows[r], end)).value_or(0.0));
        aim.fingerprint = static_cast<uint32_t>(std::strtoul(CellOf(rows[r], fingerprint).c_str(), nullptr, 16));
    }
    for (BossMove& move : moves_) {
        int accumulated = 0;
        for (const BossSegment& segment : move.segments) {
            if (segment.hit && static_cast<size_t>(segment.strike) < move.strikes.size()) {
                BossStrikeAim& aim = move.strikes[static_cast<size_t>(segment.strike)].aim;
                std::sort(aim.samples.begin(), aim.samples.end(),
                          [](const BossAimSample& x, const BossAimSample& y) { return x.distance < y.distance; });
                const int hitStart = move.pre + accumulated;
                if (!aim.samples.empty() && (aim.clip != move.clip || aim.clipFrames != move.clipFrames ||
                                             aim.start != hitStart || aim.end != hitStart + segment.length)) {
                    warnings.push_back(
                        "狙いのずれの表が古い：技「" + move.name + "」の " + std::to_string(segment.strike + 1) +
                        " 刀目のクリップ・長さ・当たりの窓が、計算した時と違います（Tools/Verify/verify.py "
                        "aim を流す。それまでは古い角度のまま狙う）");
                }
            }
            accumulated += segment.length;
        }
    }
}

void BossMoveTable::ApplyRootMotion(std::string_view csv, std::vector<std::string>& warnings) {
    const auto rows = ParseCsv(csv);
    std::vector<std::pair<std::string, BossRootSample>> samples;
    if (!rows.empty()) {
        const Row& header = rows[0];
        const int clip = ColumnOf(header, "クリップ");
        const int frame = ColumnOf(header, "F");
        const int forward = ColumnOf(header, "前");
        const int right = ColumnOf(header, "右");
        const int path = ColumnOf(header, "進み");
        if (clip < 0 || frame < 0 || forward < 0 || right < 0 || path < 0) {
            warnings.push_back("クリップの動きの表：見出し（クリップ・F・前 m・右 m・進み m）が読めません");
            return;
        }
        for (size_t r = 1; r < rows.size(); ++r) {
            const std::string name = CellOf(rows[r], clip);
            const auto f = NumberOf(CellOf(rows[r], frame));
            const auto a = NumberOf(CellOf(rows[r], forward));
            const auto b = NumberOf(CellOf(rows[r], right));
            const auto c = NumberOf(CellOf(rows[r], path));
            if (name.empty() || !f || !a || !b || !c)
                continue;
            samples.emplace_back(name, BossRootSample{static_cast<float>(*f), static_cast<float>(*a),
                                                      static_cast<float>(*b), static_cast<float>(*c)});
        }
    }
    for (BossMove& move : moves_) {
        move.rootMotion.clear();
        if (move.clip.empty())
            continue;
        for (const auto& [name, sample] : samples) {
            if (name == move.clip)
                move.rootMotion.push_back(sample);
        }
        std::sort(move.rootMotion.begin(), move.rootMotion.end(),
                  [](const BossRootSample& x, const BossRootSample& y) { return x.frame < y.frame; });
        if (move.type == BossMoveType::Pierce && move.rootMotion.size() < 2)
            warnings.push_back("技「" + move.name + "」のクリップ「" + move.clip +
                               "」の動きがクリップの動きの表にありません（追尾を止めてから一定の速さで駆けます）");
    }
}

float BossMoveTable::AimDegrees(const BossStrikeData& strike, float distance) {
    const std::vector<BossAimSample>& samples = strike.aim.samples;
    if (samples.empty())
        return 0.0f;
    if (distance <= samples.front().distance)
        return samples.front().degrees;
    for (size_t k = 1; k < samples.size(); ++k) {
        if (distance <= samples[k].distance) {
            const BossAimSample& a = samples[k - 1];
            const BossAimSample& b = samples[k];
            const float u = b.distance > a.distance ? (distance - a.distance) / (b.distance - a.distance) : 1.0f;
            return a.degrees + (b.degrees - a.degrees) * u;
        }
    }
    return samples.back().degrees;
}

} // namespace Project_TD2_2
