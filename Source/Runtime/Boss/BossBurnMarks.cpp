#include "BossBurnMarks.h"

#include <algorithm>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include "BossCsv.h"
#include "BossMath.h"
#include "BossWaves.h"
#include "../Burn/BurnField.h"
#include "../Common/FieldValues.h"
#include "../Common/GameLog.h"

namespace Project_TD2_2 {
namespace {

using namespace BossMath;
using namespace BossCsv;

// 交差の 2 本は、ボス→狙った所の向きから左右へこの角度ずつ回す（直交する X）。
constexpr float kCrossDegrees = 45.0f;
// 全角の「＠」「：」。表は日本語の入力のまま書かれることが多いので、半角と同じに読む。
constexpr std::string_view kWideAt = "\xEF\xBC\xA0";
constexpr std::string_view kWideColon = "\xEF\xBC\x9A";
constexpr std::string_view kPhaseWord = "フェーズ";
constexpr const char* kSyntaxHint =
    "（線／跡／交差／池／輪／放射。一撃だけは「交差:2」、フェーズ 2 以上だけは「輪@フェーズ2」）";

struct Shape {
    std::string_view text;
    BossBurnShape shape;
};
constexpr Shape kShapes[] = {{"線", BossBurnShape::Line},    {"跡", BossBurnShape::Trail},
                             {"交差", BossBurnShape::Cross}, {"池", BossBurnShape::Pool},
                             {"輪", BossBurnShape::Ring},    {"放射", BossBurnShape::Radial}};

// 1 以上の整数として読めるか（「2」「2.0」は 2。「0」「-1」「1.5」は読めない）。
std::optional<int> CountOf(std::string_view text) {
    const auto value = NumberOf(text);
    if (!value || *value < 1.0 || *value != static_cast<double>(RoundHalfUp(*value)))
        return std::nullopt;
    return RoundHalfUp(*value);
}

// 「交差:2@フェーズ2」の 1 項目。読めなければ空。
std::optional<BossBurnMark> ReadMark(std::string_view token) {
    std::string text = Trim(token);
    BossBurnMark mark;
    size_t length = 0;
    const size_t at = FindSeparator(text, '@', kWideAt, length);
    if (at != std::string::npos) {
        const std::string phase = Trim(std::string_view(text).substr(at + length));
        if (!StartsWith(phase, kPhaseWord))
            return std::nullopt;
        const auto number = CountOf(std::string_view(phase).substr(kPhaseWord.size()));
        if (!number)
            return std::nullopt;
        mark.minPhase = *number;
        text = Trim(std::string_view(text).substr(0, at));
    }
    const size_t colon = FindSeparator(text, ':', kWideColon, length);
    if (colon != std::string::npos) {
        const auto number = CountOf(std::string_view(text).substr(colon + length));
        if (!number)
            return std::nullopt;
        mark.strike = *number;
        text = Trim(std::string_view(text).substr(0, colon));
    }
    for (const auto& shape : kShapes) {
        if (text == shape.text)
            mark.shape = shape.shape;
    }
    if (mark.shape == BossBurnShape::None)
        return std::nullopt;
    return mark;
}

// その形を塗る動きがある型か。無い型に書いた火は塗られないまま剣だけ燃えるので、読む時に断る。
const char* ShapeProblem(BossBurnShape shape, BossMoveType type) {
    switch (shape) {
    case BossBurnShape::Line: return BossMoveTable::IsSwingType(type) ? nullptr : "線は斬撃を飛ばす型だけが残します";
    case BossBurnShape::Trail:
        return type == BossMoveType::Dash || type == BossMoveType::Pierce ? nullptr
                                                                          : "跡は瞬間突進・貫通の型だけが残します";
    case BossBurnShape::Ring:
        return type == BossMoveType::Kick || type == BossMoveType::FireOrb
                   ? nullptr
                   : "輪は回し蹴り（霞の輪）・炎爆の型だけが残します";
    case BossBurnShape::Radial: return type == BossMoveType::FireOrb ? nullptr : "放射は炎爆の型だけが残します";
    default: return BossMoveTable::IsMoveType(type) ? "移動の型には一撃が無いので火を残せません" : nullptr;
    }
}

// 「火の幅 m」「火の秒数」：1 つの数（全部の火に同じ）か、残す火と同じ数を / で並べたもの。
// 数が合わなければ警告して false（どの火がどの値か分からないので、その行は火を残さない）。
bool ReadValues(std::string_view text, const char* label, const char* unit, size_t count, BossMove& move,
                std::vector<std::optional<double>>& values) {
    const auto parts = Split(text, false);
    if (parts.empty()) {
        move.warnings.push_back(std::string(label) + "が空なので火を残しません（0 より大きい" + unit + "）");
        return false;
    }
    if (parts.size() != 1 && parts.size() != count) {
        move.warnings.push_back(std::string(label) + "「" + std::string(text) + "」の数が残す火の数（" +
                                std::to_string(count) +
                                "）と合わないので火を残しません（1 つの数か、残す火と同じ数を / で並べる）");
        return false;
    }
    values.clear();
    for (size_t k = 0; k < count; ++k) {
        const auto value = NumberOf(parts[parts.size() == 1 ? 0 : k]);
        values.push_back(value && *value > 0.0 ? value : std::nullopt);
    }
    return true;
}

bool Applies(const BossBurnMark& mark, int strike, int phase) {
    return mark.shape != BossBurnShape::None && phase >= mark.minPhase &&
           (mark.strike == 0 || mark.strike == strike + 1);
}

Vec3 Floor(const Boss& boss, Vec3 point) { return {point.x, boss.ground.y, point.z}; }

void LogPaint(const Boss& boss, const BossMove& move, int strike, const BossBurnMark& mark, const char* geometry) {
    GameLog::InfoBounded<384>("Burn", "Paint %s tick=%llu move=%s strike=%d width=%.3f seconds=%.3f%s%s",
                              BossMoveTable::BurnKey(mark.shape), static_cast<unsigned long long>(boss.tick),
                              move.name.c_str(), strike + 1, static_cast<double>(mark.width),
                              static_cast<double>(mark.seconds), *geometry ? " " : "", geometry);
}

void PaintPool(BossFrame& frame, const BossMove& move, int strike, const BossBurnMark& mark, Vec3 center) {
    const float radius = mark.width * 0.5f;
    BurnFieldAccess::PaintDisc(frame.world, center, radius, mark.seconds);
    char geometry[128]{};
    std::snprintf(geometry, sizeof(geometry), "center=(%.3f,%.3f) radius=%.3f", static_cast<double>(center.x),
                  static_cast<double>(center.z), static_cast<double>(radius));
    LogPaint(frame.boss, move, strike, mark, geometry);
}

// 跡の記録（始まりと終わりと長さ）。
void LogTrail(const Boss& boss, const BossMove& move, const BossBurnMark& mark, Vec3 from, Vec3 to) {
    char geometry[192]{};
    std::snprintf(geometry, sizeof(geometry), "from=(%.3f,%.3f) to=(%.3f,%.3f) length=%.3f",
                  static_cast<double>(from.x), static_cast<double>(from.z), static_cast<double>(to.x),
                  static_cast<double>(to.z), static_cast<double>(FlatLength(Sub(to, from))));
    LogPaint(boss, move, 0, mark, geometry);
}

// 交差：center で、2 本の線分が中点で交わる X。toward はボスから狙った所への向き。
void PaintCross(BossFrame& frame, const BossMove& move, int strike, const BossBurnMark& mark, Vec3 center,
                Vec3 toward) {
    const Boss& boss = frame.boss;
    const float half = boss.burnCrossLength * 0.5f;
    for (const float sign : {1.0f, -1.0f}) {
        const Vec3 along = Mul(RotateY(toward, sign * kCrossDegrees * kRadiansPerDegree), half);
        BurnFieldAccess::PaintSegment(frame.world, Sub(center, along), Add(center, along), mark.width, mark.seconds);
    }
    char geometry[160]{};
    std::snprintf(geometry, sizeof(geometry), "center=(%.3f,%.3f) length=%.3f yaw=%.4f", static_cast<double>(center.x),
                  static_cast<double>(center.z), static_cast<double>(boss.burnCrossLength),
                  static_cast<double>(YawOf(toward)));
    LogPaint(boss, move, strike, mark, geometry);
}

} // namespace

void BossBurnMarks::Read(std::string_view shapes, std::string_view widths, std::string_view seconds, BossMove& move) {
    move.burnMarkCount = 0;
    const std::string text = Trim(shapes);
    if (text.empty() || text == "なし")
        return;
    const auto tokens = Split(text, false);
    std::vector<std::optional<double>> widthValues, secondValues;
    if (!ReadValues(widths, "火の幅", "m", tokens.size(), move, widthValues) ||
        !ReadValues(seconds, "火の秒数", "秒", tokens.size(), move, secondValues))
        return;
    for (size_t k = 0; k < tokens.size(); ++k) {
        const std::string token = Trim(tokens[k]);
        auto mark = ReadMark(token);
        if (!mark) {
            move.warnings.push_back("残す火「" + token + "」が読めないので、その火を残しません" + kSyntaxHint);
            continue;
        }
        if (const char* problem = ShapeProblem(mark->shape, move.type)) {
            move.warnings.push_back("残す火「" + token + "」：" + problem + "（この行では残しません）");
            continue;
        }
        if (mark->strike > move.hitCount) {
            move.warnings.push_back("残す火「" + token + "」：この技の一撃は " + std::to_string(move.hitCount) +
                                    " つなので、その火を残しません");
            continue;
        }
        if (!widthValues[k]) {
            move.warnings.push_back("火の幅「" + std::string(widths) + "」の「" + token +
                                    "」の分が読めないので、その火を残しません（0 より大きい m）");
            continue;
        }
        if (!secondValues[k]) {
            move.warnings.push_back("火の秒数「" + std::string(seconds) + "」の「" + token +
                                    "」の分が読めないので、その火を残しません（0 より大きい秒）");
            continue;
        }
        if (move.burnMarkCount >= static_cast<int>(kBossBurnMarkCapacity)) {
            move.warnings.push_back("残す火は " + std::to_string(kBossBurnMarkCapacity) + " つまでなので「" + token +
                                    "」は残しません");
            continue;
        }
        mark->width = static_cast<float>(*widthValues[k]);
        mark->seconds = static_cast<float>(*secondValues[k]);
        move.burnMarks[static_cast<size_t>(move.burnMarkCount++)] = *mark;
    }
}

const BossBurnMark* BossBurnMarks::Find(const BossMove& move, BossBurnShape shape, int strike, int phase) {
    for (int k = 0; k < move.burnMarkCount; ++k) {
        const BossBurnMark& mark = move.burnMarks[static_cast<size_t>(k)];
        if (mark.shape == shape && Applies(mark, strike, phase))
            return &mark;
    }
    return nullptr;
}

bool BossBurnMarks::StrikeLeaves(const BossMove& move, int strike, int phase) {
    for (int k = 0; k < move.burnMarkCount; ++k) {
        if (Applies(move.burnMarks[static_cast<size_t>(k)], strike, phase))
            return true;
    }
    return false;
}

bool BossBurnMarks::AllFire(const Boss& boss) {
    return boss.allFireFromPhase > 0 && boss.lastPhaseNumber >= boss.allFireFromPhase;
}

void BossBurnMarks::LightBlade(Boss& boss, const BossMove& move) {
    // 火を残すのが 1 撃だけの技も、技の間ずっと燃やす（どの技が火の技かを、プレイヤーが構えから読めるように）。
    // 全部の攻撃を火にするフェーズでは、火を残さない技も燃やす。
    boss.bladeLit = AllFire(boss) && !BossMoveTable::IsMoveType(move.type);
    for (int k = 0; k < move.burnMarkCount; ++k)
        boss.bladeLit = boss.bladeLit || boss.lastPhaseNumber >= move.burnMarks[static_cast<size_t>(k)].minPhase;
    GameLog::InfoBounded<192>("Boss", "BladeLit tick=%llu move=%s lit=%d phase=%d",
                              static_cast<unsigned long long>(boss.tick), move.name.c_str(),
                              static_cast<int>(boss.bladeLit), boss.lastPhaseNumber);
}

void BossBurnMarks::ArmWave(const Boss& boss, const BossMove& move, BossWave& wave) {
    // ナイフの strike は扇の何本目か、輪は一撃しかないので、どちらも技の 1 撃目として見る。
    const int strike = wave.knife || wave.ring ? 0 : wave.strike;
    // 火の見た目と当たり（プレイヤーが燃える）は、全部の攻撃を火にするフェーズでも付く。地面に塗る火は表の「残す火」だけ。
    wave.fire = AllFire(boss) || StrikeLeaves(move, strike, boss.lastPhaseNumber);
    if (wave.knife)
        return;
    const BossBurnMark* mark =
        Find(move, wave.ring ? BossBurnShape::Ring : BossBurnShape::Line, strike, boss.lastPhaseNumber);
    if (mark == nullptr)
        return;
    wave.burnWidth = mark->width;
    wave.burnSeconds = mark->seconds;
    wave.burnFrom = wave.position;
    // 線は飛んでいる間に少しずつ塗るので、放った時に 1 回だけ知らせる。輪は広がりきった時（RingEnded）に知らせる。
    if (!wave.ring)
        LogPaint(boss, move, strike, *mark, "");
}

void BossBurnMarks::Released(BossFrame& frame, const BossMove& move, int strike) {
    Boss& boss = frame.boss;
    // 炎爆は、火の玉が着弾した時に塗る（OrbLanded・OrbSpread）。
    if (move.type == BossMoveType::FireOrb)
        return;
    if (const BossBurnMark* cross = Find(move, BossBurnShape::Cross, strike, boss.lastPhaseNumber)) {
        // 狙った所（プレイヤーの足元。いなければボスの前、線の長さの半分）。
        const Vec3 forward = Forward(boss.yaw);
        const Vec3 center = frame.player != nullptr ? Floor(boss, frame.playerCenter)
                                                    : Add(boss.ground, Mul(forward, boss.burnCrossLength * 0.5f));
        const Vec3 toward = FlatNormalize(Sub(center, boss.ground), forward);
        // この一撃で放った斬撃があれば、それが狙った所へ届いて爆ぜるまで待つ（地面が先に燃えない）。
        BossWave* carrier = nullptr;
        for (auto& wave : boss.waves) {
            if (wave.active && !wave.knife && !wave.ring && wave.move == boss.move && wave.strike == strike &&
                (carrier == nullptr || wave.id > carrier->id))
                carrier = &wave;
        }
        if (carrier != nullptr) {
            carrier->crossPending = true;
            carrier->crossCenter = center;
            carrier->crossToward = toward;
            carrier->crossWidth = cross->width;
            carrier->crossSeconds = cross->seconds;
            carrier->crossReach = FlatLength(Sub(center, carrier->position));
        } else {
            PaintCross(frame, move, strike, *cross, center, toward);
        }
    }
    const BossBurnMark* pool = Find(move, BossBurnShape::Pool, strike, boss.lastPhaseNumber);
    if (pool == nullptr)
        return;
    // 上段溜めは、振り下ろした剣が地面を打つ所（ボスの前）。ほかの型はボスの足元。
    const Vec3 center = move.type == BossMoveType::Overhead
                            ? Add(boss.ground, Mul(Forward(boss.yaw), boss.burnPoolForward))
                            : boss.ground;
    PaintPool(frame, move, strike, *pool, center);
}

void BossBurnMarks::DashLanded(BossFrame& frame, const BossMove& move) {
    const Boss& boss = frame.boss;
    // 突進は 1 撃目の前の動きなので、1 撃目の火として見る。
    const BossBurnMark* mark = Find(move, BossBurnShape::Trail, 0, boss.lastPhaseNumber);
    if (mark == nullptr)
        return;
    const Vec3 from = Floor(boss, boss.dashFrom), to = Floor(boss, boss.dashTo);
    BurnFieldAccess::PaintSegment(frame.world, from, to, mark->width, mark->seconds);
    LogTrail(boss, move, *mark, from, to);
}

void BossBurnMarks::PierceMoved(BossFrame& frame, const BossMove& move, Vec3 from, Vec3 to) {
    const Boss& boss = frame.boss;
    // 駆けるのは 1 撃目の前からなので、1 撃目の火として見る（瞬間突進と同じ）。
    const BossBurnMark* mark = Find(move, BossBurnShape::Trail, 0, boss.lastPhaseNumber);
    if (mark == nullptr || FlatLength(Sub(to, from)) <= 0.0f)
        return;
    BurnFieldAccess::PaintSegment(frame.world, Floor(boss, from), Floor(boss, to), mark->width, mark->seconds);
}

void BossBurnMarks::PierceLanded(const Boss& boss, const BossMove& move, Vec3 from, Vec3 to) {
    if (const BossBurnMark* mark = Find(move, BossBurnShape::Trail, 0, boss.lastPhaseNumber))
        LogTrail(boss, move, *mark, Floor(boss, from), Floor(boss, to));
}

void BossBurnMarks::WaveLanded(BossFrame& frame, const BossMove& move, BossWave& wave) {
    if (!wave.crossPending)
        return;
    wave.crossPending = false;
    Boss& boss = frame.boss;
    // 狙った所まで届かずに消えた斬撃（遠すぎた）は、消えた所で爆ぜる。
    const Vec3 center = wave.travelled >= wave.crossReach ? wave.crossCenter : Floor(boss, wave.position);
    // 外れても地面で爆ぜる（当たった時は HitPlayer が同じ爆発を出しているので足さない）。
    if (!wave.struck) {
        // 爆発のエフェクトがあるシーンでは、叩きつけの爆発を小さく出す。
        const bool burst = !!boss.burstEffect.IsSet() && boss.crossBurstScale > 0.0f;
        boss.feedback.burstPending = burst;
        boss.feedback.burstScale = boss.crossBurstScale;
        BossWaves::AddBlast(boss, {.pushPending = true,
                                   .effectPending = true,
                                   .fire = true,
                                   .burst = burst,
                                   .burstScale = boss.burstScale * boss.crossBurstScale,
                                   .scale = 1.0f,
                                   .position = {center.x, boss.ground.y + boss.bodyHalfHeight, center.z}});
    }
    BossBurnMark mark;
    mark.shape = BossBurnShape::Cross;
    mark.width = wave.crossWidth;
    mark.seconds = wave.crossSeconds;
    PaintCross(frame, move, wave.strike, mark, center, wave.crossToward);
}

void BossBurnMarks::OrbLanded(BossFrame& frame, const BossMove& move, int strike, Vec3 center) {
    if (const BossBurnMark* pool = Find(move, BossBurnShape::Pool, strike, frame.boss.lastPhaseNumber))
        PaintPool(frame, move, strike, *pool, Floor(frame.boss, center));
}

void BossBurnMarks::OrbSpread(BossFrame& frame, const BossMove& move, int strike, Vec3 center, float fromRadius,
                              float toRadius, float yaw) {
    const Boss& boss = frame.boss;
    const BossBurnMark* mark = Find(move, BossBurnShape::Radial, strike, boss.lastPhaseNumber);
    const int count = std::max(1, boss.fireOrbRadialCount);
    if (mark == nullptr || !(toRadius > fromRadius))
        return;
    const Vec3 floor = Floor(boss, center);
    // 1 本目は、ボス→着弾の向きから半分の間だけ回す（ボスへまっすぐ戻る線にしない）。
    const float step = kTau / static_cast<float>(count);
    for (int k = 0; k < count; ++k) {
        const Vec3 out = Forward(yaw + step * (static_cast<float>(k) + 0.5f));
        BurnFieldAccess::PaintSegment(frame.world, Add(floor, Mul(out, fromRadius)), Add(floor, Mul(out, toRadius)),
                                      mark->width, mark->seconds);
    }
    // 塗り始めと塗り終えた時だけ記録する（毎 tick 少しずつ伸ばすので）。
    if (fromRadius <= 0.0f ||
        toRadius >= std::max(boss.kickRingStartRadius, BossMoveTable::Strike(move, strike).size)) {
        char geometry[160]{};
        std::snprintf(geometry, sizeof(geometry), "center=(%.3f,%.3f) from=%.3f to=%.3f count=%d",
                      static_cast<double>(floor.x), static_cast<double>(floor.z), static_cast<double>(fromRadius),
                      static_cast<double>(toRadius), count);
        LogPaint(boss, move, strike, *mark, geometry);
    }
}

void BossBurnMarks::RingEnded(BossFrame& frame, const BossMove& move, const BossWave& wave) {
    if (!(wave.burnWidth > 0.0f))
        return;
    BurnFieldAccess::PaintRing(frame.world, wave.position, wave.maxRadius, wave.burnWidth, wave.burnSeconds);
    BossBurnMark mark;
    mark.shape = BossBurnShape::Ring;
    mark.width = wave.burnWidth;
    mark.seconds = wave.burnSeconds;
    char geometry[128]{};
    std::snprintf(geometry, sizeof(geometry), "center=(%.3f,%.3f) radius=%.3f", static_cast<double>(wave.position.x),
                  static_cast<double>(wave.position.z), static_cast<double>(wave.maxRadius));
    LogPaint(frame.boss, move, 0, mark, geometry);
}

} // namespace Project_TD2_2
