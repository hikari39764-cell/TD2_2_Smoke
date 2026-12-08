#include "SerpentMotion.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "../Common/GameLog.h"
#include "../Common/VectorMath.h"
#include "SerpentPath.h"

namespace Project_TD2_2::SerpentMotion {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;
using VectorMath::Add;
using VectorMath::Cross;
using VectorMath::Difference;
using VectorMath::Dot;
using VectorMath::Length;
using VectorMath::Lerp;
using VectorMath::Normalize;
using VectorMath::Scale;

// 追跡戦の輪の点の数。
constexpr size_t kLoopPoints = 720;
// 頭が通った所を記録する間を決める時に、記録の点の数から残しておく数（尾の端を補間する分）。
constexpr size_t kTrailSpare = 8;
// 1 tick に記録へ足す点の上限（頭が大きく跳んだ時に回り続けない）。
constexpr int kMaxRecordPerTick = 64;
// 演出の資産の時刻とのずれ：これより大きければその場で合わせ、小さければこの秒でならして寄せる。
constexpr float kScriptSnapSeconds = 0.25f;
constexpr float kScriptFollowSeconds = 0.3f;
// 上の向きを世界の上へ戻す強さ：頭の前の向きの |y| が kUpRelaxFull 以下で全部、kUpRelaxStop 以上で戻さない
// （真上・真下を向いている間は、世界の上が前とほぼ重なって決まらないので、前の上の向きを回して続けるだけ）。
constexpr float kUpRelaxFull = 0.75f;
constexpr float kUpRelaxStop = 0.97f;
// 演出を飛ばした時に、決まった道筋をたどり直す間（秒）。
constexpr float kJumpStepSeconds = 1.0f / 60.0f;
// 背骨の尾の端を、最後に取った点からこの割合（間に対して）より離れていれば足す。
constexpr float kTailMinShare = 0.05f;
// 輪の向きを測る時の前後の長さ (m)。
constexpr float kTangentMeters = 1.0f;
// 向きを変えるのは、プレイヤーが保つ距離のこの倍より近く、進む先のこの道のりより先にいる時（真横は数えない）。
constexpr float kReverseNearShare = 1.3f;
constexpr float kReverseMinAhead = 20.0f;
// プレイヤーが真後ろ・同じ高さのこの幅の中にいる間は、よける側を決めない (m)。
constexpr float kEvadeDeadMeters = 4.0f;
// 輪へ戻り始める距離の下限：戻る先に着いたと見なす距離（chaseLookAheadMeters）のこの倍。
constexpr float kReturnStartOverArrive = 2.0f;
constexpr float kTiny = 1e-5f;
// 首の構え：曲線の長さを測る刻みの数と、取っ手の長さを解く回数。取っ手の長さの下限（頭と胸の距離に対する割合）と
// 上限（首の長さに対する割合）。首が伸び切ったと見なす、頭と胸の距離（首の長さに対する割合）。構え始めの形から
// 曲線へ移る秒。胸の進む向きを測る、後ろの長さ (m)。首にできる長さの下限 (m)。
constexpr int kNeckSegments = 48;
constexpr int kNeckSolveSteps = 14;
constexpr float kNeckHandleLow = 0.2f;
constexpr float kNeckHandleHigh = 0.9f;
constexpr float kNeckTaut = 0.985f;
constexpr float kNeckBlendSeconds = 0.35f;
constexpr float kChestBackMeters = 4.0f;
constexpr float kNeckMinMeters = 8.0f;
// 首と胴の継ぎ目（胸）を丸める：継ぎ目の前後この長さ (m) の背骨の点を、隣とならす（継ぎ目で強く、端で 0）。ならしの
// 広がり (m。大きいほど大きな半径で丸まる) と、ならす回数の上限。
constexpr float kJoinSmoothMeters = 10.0f;
constexpr float kJoinSmoothSigma = 3.5f;
constexpr int kJoinSmoothMaxPasses = 24;
// 首の構えを終えて首の形を跡へ写す時に、胸の所の角を丸める：胸の後ろの跡の点の数、首の胸寄りのならす点の数、
// ならす回数。
constexpr int kEndTrailPoints = 7;
constexpr int kEndNeckPoints = 9;
constexpr int kEndSmoothPasses = 12;
// 頭の付け根の角を丸める：頭の真後ろの線へ寄せる首の点の数（頭に近いほど強く寄せる）、寄せた所と元の曲線の継ぎ目を
// ならすために足す点の数、頭の先へ仮に延ばす点の数、ならす回数。
constexpr int kHeadRoundPoints = 12;
constexpr int kHeadRelaxExtra = 3;
constexpr int kHeadAheadPoints = 3;
constexpr int kHeadRelaxPasses = 4;
// 伸び切った首に引きずられる胸が曲がれる、いちばん小さい半径 (m)。胸は進んでいた向きから少しずつ頭の方へ向きを変え、
// 胴の通る跡に角を作らない。
constexpr float kChestTurnRadius = 14.0f;

// 頭が通った所を記録する間 (m)：演出と追跡戦の長い方の体が、記録の点の数に収まる間。
float RecordSpacing(const Serpent& serpent) {
    const float longest = std::max({serpent.showLength, serpent.serpentLength, serpent.arenaLength});
    return std::max(serpent.spineSpacing, longest / static_cast<float>(kSerpentTrailCapacity - kTrailSpare));
}

// 背骨の点の間：今の長さの上限が背骨の点の数に収まる間（下限は spineSpacing）。
float SpineSpacing(const Serpent& serpent) {
    return std::max(serpent.spineSpacing,
                    std::max(0.0f, serpent.lengthCap) / static_cast<float>(kSerpentSpineCapacity - 2));
}

// 記録の、新しい方から index 番目の点（0 が最新）。
const SerpentTrailPoint& Newest(const SerpentTrail& trail, size_t index) {
    return trail.points[(trail.next + kSerpentTrailCapacity - 1 - index) % kSerpentTrailCapacity];
}

void Push(SerpentTrail& trail, Vec3 position, float time) {
    trail.points[trail.next] = {position, time};
    trail.next = (trail.next + 1) % kSerpentTrailCapacity;
    trail.count = std::min(trail.count + 1, kSerpentTrailCapacity);
}

// 頭の今の所までを、記録の間ごとに記録へ足す（最初の 1 点はそのまま記録する）。
void Record(Serpent& serpent, Vec3 head) {
    SerpentTrail& trail = serpent.trail;
    if (trail.count == 0) {
        Push(trail, head, serpent.clock);
        return;
    }
    const float spacing = RecordSpacing(serpent);
    Vec3 from = Newest(trail, 0).position;
    float fromTime = Newest(trail, 0).time;
    float gap = Length(Difference(head, from));
    for (int i = 0; i < kMaxRecordPerTick && gap >= spacing; ++i) {
        const float t = spacing / gap;
        from = Lerp(from, head, t);
        fromTime = Lerp(fromTime, serpent.clock, t);
        Push(trail, from, fromTime);
        gap = Length(Difference(head, from));
    }
}

// 首と胴の継ぎ目（頭から道のり joinArc の所）の前後の背骨の点を、隣とならして角を丸める。継ぎ目で強く、
// kJoinSmoothMeters 離れた所で 0（そこから先の首の形と胴の跡は変えない）。回数は、点の間が変わっても同じ広がりになる数。
void SmoothJoin(SerpentState& state, float joinArc, float spacing) {
    if (spacing <= kTiny || state.spineCount < 5)
        return;
    const float center = joinArc / spacing;
    const float half = kJoinSmoothMeters / spacing;
    const int first = std::max(1, static_cast<int>(std::ceil(center - half)));
    const int last = std::min(static_cast<int>(state.spineCount) - 2, static_cast<int>(std::floor(center + half)));
    if (last < first)
        return;
    const float spread = kJoinSmoothSigma / spacing;
    const int passes = std::clamp(static_cast<int>(std::lround(2.0f * spread * spread)), 1, kJoinSmoothMaxPasses);
    for (int pass = 0; pass < passes; ++pass) {
        Vec3 previous = state.spine[first - 1].position;
        for (int i = first; i <= last; ++i) {
            const float weight = VectorMath::Clamp01(1.0f - std::fabs(static_cast<float>(i) - center) / half);
            const Vec3 here = state.spine[i].position;
            const Vec3 middle = Lerp(previous, state.spine[i + 1].position, 0.5f);
            state.spine[i].position = Lerp(here, middle, 0.5f * weight);
            previous = here;
        }
    }
}

// 背骨：頭 → 記録の新しい順の折れ線を、頭から間ごとに取り直す。長さの上限で切り、尾の端は上限ちょうどに置く。
// 首の構えの間は、頭と記録の間に首の曲線（頭の次の点 → 胸）が入る（記録の先頭は胸）。
void BuildSpine(Serpent& serpent) {
    SerpentState& state = serpent.state;
    const SerpentTrail& trail = serpent.trail;
    const SerpentNeckRuntime& neck = serpent.neck;
    const float cap = std::max(0.0f, serpent.lengthCap);
    const float spacing = SpineSpacing(serpent);
    const size_t lead = neck.active ? kSerpentNeckPoints - 1 : 0;
    const float chestAge = lead > 0 && trail.count > 0 ? std::max(0.0f, serpent.clock - Newest(trail, 0).time) : 0.0f;
    state.spine[0] = {state.headPosition, 0.0f};
    size_t count = 1;
    float walked = 0.0f;
    float nextArc = spacing;
    Vec3 a = state.headPosition;
    float aAge = 0.0f;
    bool capped = false;
    for (size_t i = 0; i < lead + trail.count && !capped; ++i) {
        Vec3 b{};
        float bAge = 0.0f;
        if (i < lead) {
            b = neck.points[i + 1];
            bAge = chestAge * static_cast<float>(i + 1) / static_cast<float>(lead);
        } else {
            const SerpentTrailPoint& point = Newest(trail, i - lead);
            b = point.position;
            bAge = std::max(0.0f, serpent.clock - point.time);
        }
        const float length = Length(Difference(b, a));
        const float end = std::min(walked + length, cap);
        while (count < kSerpentSpineCapacity && nextArc <= end) {
            const float t = length > kTiny ? (nextArc - walked) / length : 1.0f;
            state.spine[count++] = {Lerp(a, b, t), Lerp(aAge, bAge, t)};
            nextArc += spacing;
        }
        if (walked + length >= cap) {
            // 上限はこの区間の中：尾の端を上限ちょうどに置く。
            const float t = length > kTiny ? (cap - walked) / length : 1.0f;
            a = Lerp(a, b, t);
            aAge = Lerp(aAge, bAge, t);
            walked = cap;
            capped = true;
            break;
        }
        walked += length;
        a = b;
        aAge = bAge;
    }
    // 尾の端（上限か、記録の最も古い点）を、最後に取った点から離れていれば足す。
    if (count < kSerpentSpineCapacity && walked - (nextArc - spacing) > kTailMinShare * spacing)
        state.spine[count++] = {a, aAge};
    state.spineCount = count;
    state.bodyLength = walked;
    // 首の構えの間：首の曲線と胴の跡の継ぎ目（胸）の角を丸める。
    if (neck.active)
        SmoothJoin(state, neck.solved, spacing);
}

// ---- 首の構え

// 3 次のベジェ曲線の上の点（t は 0〜1）。
Vec3 Bezier(Vec3 p0, Vec3 p1, Vec3 p2, Vec3 p3, float t) {
    const float u = 1.0f - t;
    return Add(Add(Scale(p0, u * u * u), Scale(p1, 3.0f * u * u * t)),
               Add(Scale(p2, 3.0f * u * t * t), Scale(p3, t * t * t)));
}

// 首の曲線の制御点：頭 → 頭の後ろへ出た点 → 胸の前へ出た点 → 胸。
struct NeckCurve {
    Vec3 p0{};
    Vec3 p1{};
    Vec3 p2{};
    Vec3 p3{};
};

// 取っ手の長さ handle (m) の首の曲線。頭の後ろは見る向きの逆へ、胸は進む向きへ出て行く。どちらも lift だけ上へ起こし、
// side だけ横へ互い違いに逃がす（頭を胸へ引くと、余った首が上と横へたわんで S 字になる）。胸で胴の向きから起き上がる
// 角は、背骨を作る時に丸める（SmoothJoin。取っ手を寝かせて角を消すと、頭の後ろの山がきつく折れる）。
NeckCurve CurveOf(const Serpent& serpent, float handle) {
    const SerpentNeckRuntime& neck = serpent.neck;
    const Vec3 up{0.0f, 1.0f, 0.0f};
    const Vec3 head = serpent.state.headPosition;
    const Vec3 back = Scale(Normalize(serpent.state.headForward, neck.chestForward), -1.0f);
    const Vec3 across = Normalize(Cross(up, Difference(head, neck.chest)),
                                  Normalize(Cross(up, neck.chestForward), Vec3{1.0f, 0.0f, 0.0f}));
    const Vec3 outHead = Normalize(Add(Add(back, Scale(up, neck.lift)), Scale(across, neck.side)), back);
    const Vec3 outChest =
        Normalize(Add(Add(neck.chestForward, Scale(up, neck.lift)), Scale(across, -neck.side)), neck.chestForward);
    return {head, Add(head, Scale(outHead, handle)), Add(neck.chest, Scale(outChest, handle)), neck.chest};
}

float CurveLength(const NeckCurve& curve) {
    float length = 0.0f;
    Vec3 a = curve.p0;
    for (int k = 1; k <= kNeckSegments; ++k) {
        const Vec3 b = Bezier(curve.p0, curve.p1, curve.p2, curve.p3,
                              static_cast<float>(k) / static_cast<float>(kNeckSegments));
        length += Length(Difference(b, a));
        a = b;
    }
    return length;
}

// 折れ線 line（道のり arcs、点の数 count）を、道のりで等しく刻んだ kSerpentNeckPoints 個の点へ取り直す。
void Resample(const Vec3* line, const float* arcs, size_t count, Vec3* out) {
    const float total = arcs[count - 1];
    size_t seg = 1;
    for (size_t i = 0; i < kSerpentNeckPoints; ++i) {
        const float target = total * static_cast<float>(i) / static_cast<float>(kSerpentNeckPoints - 1);
        while (seg + 1 < count && arcs[seg] < target)
            ++seg;
        const float span = std::max(arcs[seg] - arcs[seg - 1], kTiny);
        out[i] = Lerp(line[seg - 1], line[seg], VectorMath::Clamp01((target - arcs[seg - 1]) / span));
    }
}

// 折れ線 line（count 点）を、隣とならす。weights が 0 の点は動かさない（両端はいつも動かさない）。
void Relax(Vec3* line, const float* weights, int count, int passes) {
    for (int pass = 0; pass < passes; ++pass) {
        Vec3 previous = line[0];
        for (int i = 1; i + 1 < count; ++i) {
            const Vec3 here = line[i];
            line[i] = Lerp(here, Lerp(previous, line[i + 1], 0.5f), 0.5f * weights[i]);
            previous = here;
        }
    }
}

// 首の点の、頭の付け根の角を丸める。曲線は頭の後ろから lift の分だけ起き上がって出るので、頭の付け根に角ができる
// （頭だけが首から折れて見える）。頭に近い点ほど強く、頭の真後ろ（見ている向きの逆）の線へ寄せ、寄せた所と元の曲線の
// 継ぎ目をならす（頭と、頭の先へ仮に延ばした点は動かさない）。
void RoundNeckHead(Serpent& serpent) {
    SerpentNeckRuntime& neck = serpent.neck;
    const int last = static_cast<int>(kSerpentNeckPoints) - 1;
    const float step = std::max(neck.length / static_cast<float>(last), 0.1f);
    const Vec3 head = neck.points[0];
    const Vec3 forward = Normalize(serpent.state.headForward, Difference(neck.points[0], neck.points[1]));
    const int reach = std::min(kHeadRoundPoints, last - 1);
    for (int i = 1; i < reach; ++i) {
        const float share = 1.0f - static_cast<float>(i) / static_cast<float>(reach);
        const Vec3 behind = Add(head, Scale(forward, -step * static_cast<float>(i)));
        neck.points[i] = Lerp(neck.points[i], behind, share * std::sqrt(share));
    }
    std::array<Vec3, kHeadAheadPoints + kHeadRoundPoints + kHeadRelaxExtra + 1> line{};
    std::array<float, kHeadAheadPoints + kHeadRoundPoints + kHeadRelaxExtra + 1> weights{};
    const int along = std::min(reach + kHeadRelaxExtra, last);
    int count = 0;
    for (int i = kHeadAheadPoints; i >= 1; --i)
        line[count++] = Add(head, Scale(forward, step * static_cast<float>(i)));
    line[count++] = head;
    for (int i = 1; i <= along; ++i) {
        weights[count] = VectorMath::Clamp01(static_cast<float>(along - i) / static_cast<float>(kHeadRelaxExtra));
        line[count++] = neck.points[i];
    }
    Relax(line.data(), weights.data(), count, kHeadRelaxPasses);
    for (int i = 1; i <= along; ++i)
        neck.points[i] = line[kHeadAheadPoints + i];
}

// 首の構えを終える時：首の曲線と胴の跡の継ぎ目（胸）の角を丸める。胸の後ろの跡の点と首の点を 1 本につないで、胸の所を
// いちばん強くならす（跡の点も動かす）。
void RoundChestJoin(Serpent& serpent) {
    SerpentTrail& trail = serpent.trail;
    SerpentNeckRuntime& neck = serpent.neck;
    const int last = static_cast<int>(kSerpentNeckPoints) - 1;
    const auto trailIndex = [&trail](int back) {
        return (trail.next + kSerpentTrailCapacity - 1 - static_cast<size_t>(back)) % kSerpentTrailCapacity;
    };
    std::array<Vec3, kEndTrailPoints + kEndNeckPoints + 1> line{};
    std::array<float, kEndTrailPoints + kEndNeckPoints + 1> weights{};
    const int behind = std::min(kEndTrailPoints, static_cast<int>(trail.count) - 1);
    const int ahead = std::min(kEndNeckPoints, last - 1);
    if (behind < 1 || ahead < 1)
        return;
    int count = 0;
    for (int back = behind; back >= 1; --back)
        line[count++] = trail.points[trailIndex(back)].position;
    const int chest = count;
    line[count++] = neck.points[last];
    for (int i = 1; i <= ahead; ++i)
        line[count++] = neck.points[last - i];
    for (int i = 0; i < count; ++i) {
        const float reach = static_cast<float>(i < chest ? behind : ahead);
        weights[i] = VectorMath::Clamp01(1.0f - std::fabs(static_cast<float>(i - chest)) / reach);
    }
    Relax(line.data(), weights.data(), count, kEndSmoothPasses);
    for (int back = behind; back >= 1; --back)
        trail.points[trailIndex(back)].position = line[behind - back];
    trail.points[trailIndex(0)].position = line[chest];
    for (int i = 0; i <= ahead; ++i)
        neck.points[last - i] = line[chest + i];
}

// 首の曲線を解く：曲線の長さが首の長さになる取っ手の長さを 2 分法で探し、道のりで等しく刻む。頭と胸が首の長さより
// 離れていれば（伸び切り）、いちばん短い取っ手のほぼまっすぐな首にする。
void SolveNeck(Serpent& serpent) {
    SerpentNeckRuntime& neck = serpent.neck;
    const float chord = Length(Difference(serpent.state.headPosition, neck.chest));
    float low = std::max(kNeckHandleLow * chord, 0.5f);
    float high = std::max(kNeckHandleHigh * neck.length, low);
    float handle = low;
    if (CurveLength(CurveOf(serpent, low)) < neck.length) {
        if (CurveLength(CurveOf(serpent, high)) <= neck.length) {
            handle = high;
        } else {
            for (int step = 0; step < kNeckSolveSteps; ++step) {
                const float mid = 0.5f * (low + high);
                if (CurveLength(CurveOf(serpent, mid)) < neck.length)
                    low = mid;
                else
                    high = mid;
            }
            handle = 0.5f * (low + high);
        }
    }
    const NeckCurve curve = CurveOf(serpent, handle);
    std::array<Vec3, kNeckSegments + 1> fine{};
    std::array<float, kNeckSegments + 1> arcs{};
    fine[0] = curve.p0;
    for (int k = 1; k <= kNeckSegments; ++k) {
        fine[k] = Bezier(curve.p0, curve.p1, curve.p2, curve.p3,
                         static_cast<float>(k) / static_cast<float>(kNeckSegments));
        arcs[k] = arcs[k - 1] + Length(Difference(fine[k], fine[k - 1]));
    }
    Resample(fine.data(), arcs.data(), fine.size(), neck.points);
    // 構え始めは、それまでの首の形（頭の通った跡）から移る。跡の頭の側は、今の頭へ寄せて使う。
    if (neck.blendLeft > 0.0f) {
        const float blend = VectorMath::Smoothstep(neck.blendLeft / kNeckBlendSeconds);
        const Vec3 shift = Difference(curve.p0, neck.from[0]);
        for (size_t i = 0; i < kSerpentNeckPoints; ++i) {
            const float share = static_cast<float>(i) / static_cast<float>(kSerpentNeckPoints - 1);
            neck.points[i] = Lerp(neck.points[i], Add(neck.from[i], Scale(shift, 1.0f - share)), blend);
        }
    }
    neck.points[0] = curve.p0;
    neck.points[kSerpentNeckPoints - 1] = curve.p3;
    neck.handle = handle;
    // 頭の付け根の角を丸める。首の長さ（胴との継ぎ目までの道のり）は、丸めた後の折れ線で測る。
    RoundNeckHead(serpent);
    float solved = 0.0f;
    for (size_t i = 1; i < kSerpentNeckPoints; ++i)
        solved += Length(Difference(neck.points[i], neck.points[i - 1]));
    neck.solved = solved;
}

// 記録の先頭の所で、体が進む向き（先頭から kChestBackMeters 後ろの点から先頭へ。長さ 1）。lead は先頭の今の位置。
Vec3 TrailForward(const SerpentTrail& trail, Vec3 lead, Vec3 fallback) {
    for (size_t i = 0; i < trail.count; ++i) {
        const Vec3 behind = Newest(trail, i).position;
        if (Length(Difference(lead, behind)) >= kChestBackMeters || i + 1 == trail.count)
            return Normalize(Difference(lead, behind), fallback);
    }
    return fallback;
}

// 胸を chest へ動かす（胴が後からたどる）。
void MoveChest(Serpent& serpent, Vec3 chest) {
    SerpentNeckRuntime& neck = serpent.neck;
    neck.chest = chest;
    Record(serpent, chest);
    neck.chestForward = TrailForward(serpent.trail, chest, neck.chestForward);
}

// v を、単位方向 from を to へ回す最小の回転で回す。
Vec3 RotateBetween(Vec3 v, Vec3 from, Vec3 to) {
    const Vec3 axis = Cross(from, to);
    const float s = Length(axis);
    const float c = Dot(from, to);
    if (s < kTiny)
        return v;
    const Vec3 k = Scale(axis, 1.0f / s);
    return Add(Add(Scale(v, c), Scale(Cross(k, v), s)), Scale(k, Dot(k, v) * (1.0f - c)));
}

// up から forward の成分を除いて長さ 1 にする。forward と重なる時は fallback。
Vec3 Perpendicular(Vec3 up, Vec3 forward, Vec3 fallback) {
    return Normalize(Difference(up, Scale(forward, Dot(up, forward))), fallback);
}

// 前の向きと直角の、どれか 1 つの向き（上の向きが決まらない時の控え）。
Vec3 AnyPerpendicular(Vec3 forward) {
    const Vec3 side = std::fabs(forward.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{0.0f, 0.0f, 1.0f};
    return Perpendicular(side, forward, {1.0f, 0.0f, 0.0f});
}

// 頭の上の向き：前の上の向きを、前の向きの回った分だけ回して続け（裏返らない）、世界の上へゆっくり戻す。
Vec3 CarryUp(const Serpent& serpent, Vec3 up, Vec3 from, Vec3 to, float dt) {
    const Vec3 fallback = AnyPerpendicular(to);
    Vec3 carried = Perpendicular(RotateBetween(up, from, to), to, fallback);
    if (serpent.upRelaxSeconds <= 0.0f)
        return carried;
    const float weight = VectorMath::Clamp01((kUpRelaxStop - std::fabs(to.y)) / (kUpRelaxStop - kUpRelaxFull));
    if (weight <= 0.0f)
        return carried;
    const Vec3 world = Perpendicular({0.0f, 1.0f, 0.0f}, to, carried);
    const float t = VectorMath::ExpFollow(dt, serpent.upRelaxSeconds) * weight;
    return Perpendicular(VectorMath::TurnToward(carried, world, t), to, carried);
}

// 演出の資産の時刻：自分の時計で進め、渡された資産の時刻へならして寄せる。
void AdvanceScriptClock(Serpent& serpent, float dt) {
    serpent.scriptSeconds += dt * serpent.scriptRate;
    if (serpent.scriptClockTicks <= 0)
        return;
    --serpent.scriptClockTicks;
    const float error = serpent.scriptTarget - serpent.scriptSeconds;
    if (!serpent.scriptClockKnown || std::fabs(error) > kScriptSnapSeconds) {
        serpent.scriptSeconds = serpent.scriptTarget;
        serpent.scriptClockKnown = true;
        return;
    }
    serpent.scriptSeconds += error * VectorMath::ExpFollow(dt, kScriptFollowSeconds);
}

// 種から決まる 0〜1 の数（xorshift）。
float Hash01(uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return static_cast<float>(state >> 8) * (1.0f / 16777216.0f);
}

// 追跡戦の輪：中心の周りに、半径と高さがなめらかに揺れる閉じた道（プレイヤーの道の中心線の真下）。大蛇は、この輪を
// 左右へ蛇行しながらたどる（SerpentPathPoint）。
void BuildLoop(const Serpent& serpent, SerpentChaseRuntime& chase) {
    const float rMin = std::min(serpent.chaseRadiusMin, serpent.chaseRadiusMax);
    const float rMax = std::max(serpent.chaseRadiusMin, serpent.chaseRadiusMax);
    const float hMin = std::min(serpent.chaseHeightMin, serpent.chaseHeightMax);
    const float hMax = std::max(serpent.chaseHeightMin, serpent.chaseHeightMax);
    const float rMid = 0.5f * (rMin + rMax);
    const float rAmp = 0.5f * (rMax - rMin);
    const float hMid = 0.5f * (hMin + hMax);
    const float hAmp = 0.5f * (hMax - hMin);
    uint32_t seed = 0x9E3779B9u ^ (static_cast<uint32_t>(serpent.chaseLoopSeed) * 2654435761u);
    if (seed == 0u)
        seed = 1u;
    float phase[5]{};
    for (float& p : phase)
        p = Hash01(seed) * VectorMath::kTau;
    chase.weavePhase = phase[4];
    chase.loop.resize(kLoopPoints);
    chase.loopArc.resize(kLoopPoints);
    for (size_t i = 0; i < kLoopPoints; ++i) {
        const float theta = VectorMath::kTau * static_cast<float>(i) / static_cast<float>(kLoopPoints);
        const float radius =
            rMid + rAmp * (0.6f * std::sin(2.0f * theta + phase[0]) + 0.4f * std::sin(3.0f * theta + phase[1]));
        const float height =
            hMid + hAmp * (0.65f * std::sin(2.0f * theta + phase[2]) + 0.35f * std::sin(3.0f * theta + phase[3]));
        chase.loop[i] = {serpent.chaseCenterX + radius * std::sin(theta), height,
                         serpent.chaseCenterZ + radius * std::cos(theta)};
    }
    float arc = 0.0f;
    for (size_t i = 0; i < kLoopPoints; ++i) {
        chase.loopArc[i] = arc;
        arc += Length(Difference(chase.loop[(i + 1) % kLoopPoints], chase.loop[i]));
    }
    chase.loopLength = arc;
}

// 大蛇がたどる道の、輪の始めから arc m の点：輪の点から、左右（水平）へ蛇行の分だけずらした所。蛇行の周期は、
// 輪を 1 周してちょうど元へ戻る数に丸める。
Vec3 SerpentPathPoint(const Serpent& serpent, const SerpentChaseRuntime& chase, float arc) {
    const Vec3 center = LoopPoint(chase, arc);
    if (serpent.chaseWeaveMeters <= 0.0f || chase.loopLength <= kTiny)
        return center;
    const float waves = std::max(1.0f, std::round(chase.loopLength / std::max(1.0f, serpent.chaseWeaveWavelength)));
    const float swing =
        serpent.chaseWeaveMeters * std::sin(VectorMath::kTau * waves * arc / chase.loopLength + chase.weavePhase);
    const Vec3 side = Normalize(Cross(LoopTangent(chase, arc), {0.0f, 1.0f, 0.0f}), {1.0f, 0.0f, 0.0f});
    return Add(center, Scale(side, swing));
}

void LogChase(const Serpent& serpent, const char* what, uint64_t tick) {
    const SerpentChaseRuntime& chase = serpent.chase;
    GameLog::InfoBounded<256>(
        "Serpent", "Chase%s tick=%llu seconds=%.3f distance=%.2f flee=%.2f speed=%.2f target=%.2f dir=%d", what,
        static_cast<unsigned long long>(tick), static_cast<double>(chase.seconds), static_cast<double>(chase.distance),
        static_cast<double>(chase.fleeSpeed), static_cast<double>(serpent.state.speed),
        static_cast<double>(chase.targetSpeed), chase.direction);
}

// 戻る先：プレイヤーにいちばん近い輪の点から、回る向きへ保つ距離だけ先の所（輪の始めからの長さ m）。
float ReturnArc(const Serpent& serpent, Vec3 player) {
    const SerpentChaseRuntime& chase = serpent.chase;
    return LoopNearestArc(chase, player) + static_cast<float>(chase.direction) * KeepDistance(serpent);
}

// 追跡戦の頭の速さの目標。戻る間は戻る速さ（returnRoom は、頭から戻る先の点までの距離 m）。それ以外は、プレイヤーが
// 頭へ近づく速さ＋強さ×（保つ距離 − 今の距離）を、逃げる速さの上限まで：遠ければ待ち、近づかれたら離れる。上限が
// 下がると、近づかれても離れ切れない。追い付いた後は下限の速さ。
float ChaseTargetSpeed(const Serpent& serpent, Vec3 player, float distance, float returnRoom) {
    const SerpentChaseRuntime& chase = serpent.chase;
    const float low = std::min(serpent.chaseMinSpeed, chase.fleeSpeed);
    if (chase.returning) {
        // 戻る速さ。ただし、待つ距離か戻る先の点に着いた時に、下限の速さまで落とし切れる速さを超えない（着いてから
        // 行き過ぎない）。
        const float room =
            std::max(0.0f, std::min(distance - serpent.chaseWaitDistance, returnRoom - serpent.chaseLookAheadMeters));
        const float brake = std::sqrt(low * low + 2.0f * std::max(1.0f, serpent.chaseSpeedChangePerSecond) * room);
        return std::min(serpent.chaseReturnSpeed, brake);
    }
    if (chase.stage == SerpentChaseStage::Caught || distance > serpent.chaseWaitDistance)
        return low;
    const Vec3 toHead = Normalize(Difference(serpent.state.headPosition, player), serpent.state.headForward);
    const float closing = std::max(0.0f, Dot(chase.playerVelocity, toHead));
    return std::clamp(closing + serpent.chaseSpeedGain * (KeepDistance(serpent) - distance), low, chase.fleeSpeed);
}

// 輪を回る向きを決め直す：プレイヤーが進む先の近くへ回り込んでいたら、向きを変えて逆へ逃げる（待ち伏せや近道で、
// 大蛇の方からプレイヤーへ飛び込まない）。続けては変えない。疲れが進んだ後は変えない（先回りすれば追い付ける）。
void StepDirection(Serpent& serpent, Vec3 player, float distance, float dt, uint64_t tick) {
    SerpentChaseRuntime& chase = serpent.chase;
    chase.reverseLeft = std::max(0.0f, chase.reverseLeft - dt);
    if (chase.returning || !chase.lastPlayerKnown || chase.reverseLeft > 0.0f || chase.loopLength <= kTiny ||
        FleeProgress(serpent) > serpent.chaseReverseUntilProgress ||
        distance > KeepDistance(serpent) * kReverseNearShare)
        return;
    const float ahead =
        std::remainder((LoopNearestArc(chase, player) - LoopNearestArc(chase, serpent.state.headPosition)) *
                           static_cast<float>(chase.direction),
                       chase.loopLength);
    if (ahead < kReverseMinAhead || ahead > serpent.chaseReverseAhead)
        return;
    chase.direction = -chase.direction;
    chase.reverseLeft = serpent.chaseReverseCooldown;
    LogChase(serpent, "Reverse", tick);
}

// プレイヤーから離れる向きへ、狙う点を道筋から外す量（右・上）を進める：近いほど大きく、プレイヤーのいる側の反対へ。
// 疲れるほど小さくし、疲れ切ったらよけない（最後の数十 m で、頭が横へ逃げ続けて届かない、とならないように）。
Vec3 StepEvade(Serpent& serpent, Vec3 player, float distance, Vec3 tangent, float dt) {
    SerpentChaseRuntime& chase = serpent.chase;
    const Vec3 up{0.0f, 1.0f, 0.0f};
    const Vec3 right = Normalize(Cross(tangent, up), {1.0f, 0.0f, 0.0f});
    const Vec3 offset = Difference(player, serpent.state.headPosition);
    const float fresh = 1.0f - FleeProgress(serpent);
    const float near =
        chase.lastPlayerKnown && !chase.returning
            ? VectorMath::Clamp01(1.0f - distance / std::max(serpent.chaseEvadeRange, 1.0f)) * fresh * fresh
            : 0.0f;
    // 真後ろ・同じ高さの近く（kEvadeDeadMeters の中）は、側が決まらないのでよけない。
    const auto away = [&](float at, float limit) {
        return std::fabs(at) > kEvadeDeadMeters ? -std::copysign(limit * near, at) : 0.0f;
    };
    chase.evadeSide = VectorMath::Approach(chase.evadeSide, away(Dot(offset, right), serpent.chaseEvadeSide),
                                           serpent.chaseEvadeSeconds, dt);
    chase.evadeUp =
        VectorMath::Approach(chase.evadeUp, away(offset.y, serpent.chaseEvadeUp), serpent.chaseEvadeSeconds, dt);
    return Add(Scale(right, chase.evadeSide), Scale(up, chase.evadeUp));
}

// 輪に沿って逃げる 1 tick：速さの目標と、頭が狙う点を決める。遠すぎれば輪を外れて、プレイヤーの前の輪の点（戻る先）へ
// 戻る。待つ距離まで近づくか、戻る先に着いたら輪へ戻る（プレイヤーが輪から遠い所にいると、戻る先まで来ても待つ距離に
// 入らない。そこで戻るのをやめないと、戻る先の周りを速いまま回り続ける）。戻る先が、戻る距離と待つ距離の差より近い
// 間は戻り始めない（着いたばかりの所へ、すぐ戻り直さない）。
void StepLoop(Serpent& serpent, Vec3 player, float distance, float dt, uint64_t tick) {
    SerpentChaseRuntime& chase = serpent.chase;
    const Vec3 head = serpent.state.headPosition;
    float returnArc = 0.0f;
    float returnRoom = 0.0f;
    if (chase.returning || distance > serpent.chaseReturnDistance) {
        returnArc = ReturnArc(serpent, player);
        returnRoom = Length(Difference(SerpentPathPoint(serpent, chase, returnArc), head));
        // 戻り始める距離は、着いたと見なす距離（chaseLookAheadMeters）より必ず広く取る（同じか狭いと、戻り始めた次の
        // tick に着いたことになり、毎 tick 切り替わって頭が震える）。
        const float startRoom = std::max(serpent.chaseReturnDistance - serpent.chaseWaitDistance,
                                         serpent.chaseLookAheadMeters * kReturnStartOverArrive);
        if (!chase.returning && returnRoom > startRoom) {
            chase.returning = true;
            LogChase(serpent, "Return", tick);
        } else if (chase.returning &&
                   (distance < serpent.chaseWaitDistance || returnRoom <= serpent.chaseLookAheadMeters)) {
            chase.returning = false;
            LogChase(serpent, "Rejoin", tick);
        }
    }
    StepDirection(serpent, player, distance, dt, tick);
    chase.targetSpeed = ChaseTargetSpeed(serpent, player, distance, returnRoom);
    const float direction = static_cast<float>(chase.direction);
    const float arc =
        chase.returning ? returnArc : LoopNearestArc(chase, head) + direction * serpent.chaseLookAheadMeters;
    const Vec3 evade = StepEvade(serpent, player, distance, Scale(LoopTangent(chase, arc), direction), dt);
    chase.carrot = Add(SerpentPathPoint(serpent, chase, arc), evade);
}

} // namespace

void ResetTrail(Serpent& serpent) {
    serpent.trail = {};
    serpent.neck = {};
    SerpentState& state = serpent.state;
    state.spineCount = 1;
    state.spine[0] = {state.headPosition, 0.0f};
    state.bodyLength = 0.0f;
}

void EndNeck(Serpent& serpent) {
    SerpentNeckRuntime& neck = serpent.neck;
    if (!neck.active)
        return;
    // 首の曲線を、胸の側から頭へ記録へ写す（頭が先頭に戻り、胴は首のあった形をそのままたどる）。写す前に、胸の所の角を
    // 丸める（丸めないと、角が跡に残り、胴がその角を尾まで順にたどる。頭の付け根は、首を解くたびに丸めてある）。
    neck.active = false;
    RoundChestJoin(serpent);
    for (size_t i = kSerpentNeckPoints - 1; i-- > 0;)
        Record(serpent, neck.points[i]);
    neck = {};
    BuildSpine(serpent);
}

bool BeginNeck(Serpent& serpent, float length) {
    EndNeck(serpent);
    SerpentTrail& trail = serpent.trail;
    SerpentNeckRuntime& neck = serpent.neck;
    const Vec3 head = serpent.state.headPosition;
    if (trail.count < 2)
        return false;
    // 頭から length m 後ろの、記録の折れ線の上の点を胸にする。そこまでの折れ線が、構え始めの首の形。
    std::array<Vec3, kSerpentTrailCapacity + 2> line{};
    std::array<float, kSerpentTrailCapacity + 2> arcs{};
    line[0] = head;
    size_t points = 1;
    size_t popped = trail.count;
    Vec3 a = head;
    float aTime = serpent.clock;
    float walked = 0.0f;
    bool found = false;
    for (size_t i = 0; i < trail.count && !found; ++i) {
        const SerpentTrailPoint& point = Newest(trail, i);
        const float step = Length(Difference(point.position, a));
        if (walked + step >= length) {
            const float t = step > kTiny ? (length - walked) / step : 1.0f;
            a = Lerp(a, point.position, t);
            aTime = Lerp(aTime, point.time, t);
            walked = length;
            popped = i;
            found = true;
        } else {
            walked += step;
            a = point.position;
            aTime = point.time;
        }
        line[points] = a;
        arcs[points] = walked;
        ++points;
    }
    // 体が首にできる長さより短い（現れたばかり）：構えない。
    if (walked < kNeckMinMeters)
        return false;
    Resample(line.data(), arcs.data(), points, neck.from);
    // 記録を胸までに切り詰め、胸を先頭にする。
    trail.next = (trail.next + kSerpentTrailCapacity - popped) % kSerpentTrailCapacity;
    trail.count -= popped;
    Push(trail, a, aTime);
    neck.active = true;
    neck.length = walked;
    neck.chest = a;
    neck.chestForward = TrailForward(trail, a, Normalize(Difference(head, a), serpent.state.headForward));
    neck.blendLeft = kNeckBlendSeconds;
    neck.lift = 0.0f;
    neck.side = 0.0f;
    SolveNeck(serpent);
    BuildSpine(serpent);
    return true;
}

void PoseHead(Serpent& serpent, Vec3 position, Vec3 forward, float lift, float side, float dt) {
    SerpentState& state = serpent.state;
    SerpentNeckRuntime& neck = serpent.neck;
    if (!neck.active) {
        // 構えていない（体が短くて構えられなかった）：ふつうに置く。
        const Vec3 velocity = dt > kTiny ? Scale(Difference(position, state.headPosition), 1.0f / dt) : Vec3{};
        SetHead(serpent, position, velocity, dt);
        return;
    }
    const Vec3 previous = state.headForward;
    const Vec3 facing = Normalize(forward, previous);
    state.speed = dt > kTiny ? Length(Difference(position, state.headPosition)) / dt : 0.0f;
    state.headUp = CarryUp(serpent, state.headUp, previous, facing, dt);
    state.headForward = facing;
    state.headPosition = position;
    neck.lift = lift;
    neck.side = side;
    // 伸び切った首は、胸を頭の方へ引きずる。
    const Vec3 toHead = Difference(position, neck.chest);
    const float distance = Length(toHead);
    const float reach = neck.length * kNeckTaut;
    const float dragged = std::max(distance - reach, 0.0f);
    if (dragged > 0.0f) {
        // 胸は、進んでいた向きから kChestTurnRadius の半径で頭の方へ向きを変えながら進む（まっすぐ頭へ引くと、頭が横へ
        // 飛び出した時に、胴の通る跡に角ができる）。それで足りない分だけ、まっすぐ頭へ寄せる。
        const Vec3 toward = Scale(toHead, 1.0f / distance);
        const Vec3 heading =
            VectorMath::TurnAtMost(Normalize(neck.chestForward, toward), toward, dragged / kChestTurnRadius, kTiny);
        Vec3 chest = Add(neck.chest, Scale(heading, dragged));
        const Vec3 rest = Difference(position, chest);
        const float restLength = Length(rest);
        if (restLength > reach && restLength > kTiny)
            chest = Add(chest, Scale(rest, (restLength - reach) / restLength));
        MoveChest(serpent, chest);
    }
    // 胴が進む速さ：首が伸び切って胸が引きずられた分だけ（頭だけが速く動く間は 0）。
    state.bodySpeed = dt > kTiny ? dragged / dt : 0.0f;
    neck.blendLeft = std::max(0.0f, neck.blendLeft - dt);
    SolveNeck(serpent);
    BuildSpine(serpent);
}

void AdvanceChest(Serpent& serpent, float meters) {
    SerpentNeckRuntime& neck = serpent.neck;
    if (!neck.active || meters <= 0.0f)
        return;
    MoveChest(serpent, Add(neck.chest, Scale(neck.chestForward, meters)));
}

void SetHead(Serpent& serpent, Vec3 position, Vec3 velocity, float dt) {
    // 首の構えの途中でふつうの動きへ戻った時は、首の形を跡へ写してから進める。
    EndNeck(serpent);
    SerpentState& state = serpent.state;
    const float speed = Length(velocity);
    const Vec3 previous = state.headForward;
    const Vec3 forward = speed > kTiny ? Scale(velocity, 1.0f / speed) : previous;
    state.headUp = CarryUp(serpent, state.headUp, previous, forward, dt);
    state.headForward = forward;
    state.headPosition = position;
    state.speed = speed;
    state.bodySpeed = speed;
    Record(serpent, position);
    BuildSpine(serpent);
}

void StepScripted(Serpent& serpent, float dt) {
    AdvanceScriptClock(serpent, dt);
    serpent.lengthCap = serpent.showLength;
    const SerpentPath::Sample sample = SerpentPath::At(serpent, serpent.scriptSeconds);
    SetHead(serpent, sample.position, sample.velocity, dt);
}

void JumpScripted(Serpent& serpent, float seconds) {
    const float end = std::max(0.0f, seconds);
    serpent.lengthCap = serpent.showLength;
    serpent.clock = 0.0f;
    const SerpentPath::Sample first = SerpentPath::At(serpent, 0.0f);
    serpent.state.headPosition = first.position;
    serpent.state.headForward = Normalize(first.velocity, {0.0f, 1.0f, 0.0f});
    serpent.state.headUp = AnyPerpendicular(serpent.state.headForward);
    serpent.state.headUp = Perpendicular(VectorMath::RotateY({0.0f, 0.0f, 1.0f}, serpent.stageYaw),
                                         serpent.state.headForward, serpent.state.headUp);
    ResetTrail(serpent);
    for (int i = 0;; ++i) {
        const float s = std::min(end, static_cast<float>(i) * kJumpStepSeconds);
        serpent.clock = s;
        const SerpentPath::Sample sample = SerpentPath::At(serpent, s);
        SetHead(serpent, sample.position, sample.velocity, kJumpStepSeconds);
        if (s >= end)
            break;
    }
    serpent.scriptSeconds = end;
    serpent.scriptClockTicks = 0;
}

void BeginChase(Serpent& serpent, Vec3 player, bool hasPlayer) {
    SerpentChaseRuntime& chase = serpent.chase;
    chase = {};
    BuildLoop(serpent, chase);
    const SerpentState& state = serpent.state;
    const bool far = hasPlayer && Length(Difference(player, state.headPosition)) > serpent.chaseReturnDistance;
    // 輪を回る向き：遠い時は、プレイヤーに近い輪の点へ入る向き、近い時は今の進む向きに沿う向き。
    float along = 0.0f;
    if (far) {
        const float join = LoopNearestArc(chase, player);
        const Vec3 approach = Normalize(Difference(LoopPoint(chase, join), state.headPosition), state.headForward);
        along = Dot(approach, LoopTangent(chase, join));
    } else {
        along = Dot(state.headForward, LoopTangent(chase, LoopNearestArc(chase, state.headPosition)));
    }
    chase.direction = along >= 0.0f ? 1 : -1;
    chase.returning = far;
    chase.targetSpeed = state.speed;
    chase.fleeSpeed = serpent.testFleeSpeed > 0.0f ? serpent.testFleeSpeed : serpent.chaseFleeSpeedStart;
    serpent.shrinkFrom = serpent.lengthCap > 0.0f ? serpent.lengthCap : serpent.serpentLength;
}

void StepChase(Serpent& serpent, Vec3 player, float dt, uint64_t tick) {
    SerpentChaseRuntime& chase = serpent.chase;
    SerpentState& state = serpent.state;
    chase.seconds += dt;
    const Vec3 head = state.headPosition;
    const float distance = Length(Difference(player, head));
    chase.distance = distance;
    if (chase.forcing && chase.lastPlayerKnown) {
        // 逃げるのをやめた後：輪を離れ、決めた速さで、プレイヤーの少し上を狙って来る（向きを変えない・よけない・
        // 戻らない。届けば、ふだんの追い付いた判定が終わらせる）。狙う高さは、追い付いたと見なす距離の半分までに
        // 収める（それより上を通ると、いちばん近づいても判定に入らず、プレイヤーの上を回り続ける）。プレイヤーが
        // 見つからない間は、ふだんどおり輪を回る。
        chase.targetSpeed = serpent.chaseForceSpeed;
        const float above = std::min(serpent.chaseForceAbove, 0.5f * serpent.chaseCatchDistance);
        chase.carrot = Add(player, {0.0f, above, 0.0f});
    } else {
        StepLoop(serpent, player, distance, dt, tick);
    }
    const float step = std::max(0.0f, serpent.chaseSpeedChangePerSecond) * dt;
    const float speed = state.speed + std::clamp(chase.targetSpeed - state.speed, -step, step);
    const Vec3 wanted = Normalize(Difference(chase.carrot, head), state.headForward);
    const float turn = serpent.chaseTurnDegreesPerSecond * VectorMath::kRadiansPerDegree * dt;
    const Vec3 forward = VectorMath::TurnAtMost(state.headForward, wanted, turn, kTiny);
    // 体の長さ：演出の長さから追跡戦の長さへ、なめらかに縮める（尾が追い付く）。
    const float shrink =
        serpent.showShrinkSeconds > 0.0f ? VectorMath::Smoothstep(chase.seconds / serpent.showShrinkSeconds) : 1.0f;
    serpent.lengthCap = Lerp(serpent.shrinkFrom, serpent.serpentLength, shrink);
    SetHead(serpent, Add(head, Scale(forward, speed * dt)), Scale(forward, speed), dt);
}

float FleeProgress(const Serpent& serpent) {
    const float span = serpent.chaseFleeSpeedStart - serpent.chaseFleeSpeedEnd;
    return span > kTiny ? VectorMath::Clamp01((serpent.chaseFleeSpeedStart - serpent.chase.fleeSpeed) / span) : 1.0f;
}

float KeepDistance(const Serpent& serpent) {
    return Lerp(serpent.chaseStartGap, serpent.chaseNearGap, FleeProgress(serpent));
}

Vec3 LoopTangent(const SerpentChaseRuntime& chase, float arc) {
    return Normalize(Difference(LoopPoint(chase, arc + kTangentMeters), LoopPoint(chase, arc - kTangentMeters)),
                     {0.0f, 0.0f, 1.0f});
}

float LoopNearestArcAround(const SerpentChaseRuntime& chase, Vec3 point, float around, float window) {
    const size_t n = chase.loop.size();
    if (n == 0 || chase.loopLength <= kTiny)
        return 0.0f;
    float a = std::fmod(around, chase.loopLength);
    if (a < 0.0f)
        a += chase.loopLength;
    const size_t middle =
        static_cast<size_t>(std::upper_bound(chase.loopArc.begin(), chase.loopArc.end(), a) - chase.loopArc.begin()) +
        n - 1;
    const size_t reach =
        std::min(n / 2, static_cast<size_t>(std::max(window, 0.0f) / (chase.loopLength / static_cast<float>(n))) + 2);
    float best = a;
    float bestDistance = -1.0f;
    for (size_t offset = 0; offset <= 2 * reach; ++offset) {
        const size_t i = (middle + n - reach + offset) % n;
        const Vec3 from = chase.loop[i];
        const Vec3 ab = Difference(chase.loop[(i + 1) % n], from);
        const float length2 = Dot(ab, ab);
        const float t = length2 > kTiny ? VectorMath::Clamp01(Dot(Difference(point, from), ab) / length2) : 0.0f;
        const Vec3 gap = Difference(point, Add(from, Scale(ab, t)));
        const float distance2 = Dot(gap, gap);
        if (bestDistance < 0.0f || distance2 < bestDistance) {
            bestDistance = distance2;
            best = chase.loopArc[i] + t * std::sqrt(length2);
        }
    }
    return best;
}

Vec3 LoopPoint(const SerpentChaseRuntime& chase, float arc) {
    const size_t n = chase.loop.size();
    if (n == 0 || chase.loopLength <= kTiny)
        return n == 0 ? Vec3{} : chase.loop.front();
    float a = std::fmod(arc, chase.loopLength);
    if (a < 0.0f)
        a += chase.loopLength;
    const size_t i =
        static_cast<size_t>(std::upper_bound(chase.loopArc.begin(), chase.loopArc.end(), a) - chase.loopArc.begin());
    const size_t from = i == 0 ? 0 : i - 1;
    const size_t to = (from + 1) % n;
    const float start = chase.loopArc[from];
    const float end = to == 0 ? chase.loopLength : chase.loopArc[to];
    const float t = end - start > kTiny ? (a - start) / (end - start) : 0.0f;
    return Lerp(chase.loop[from], chase.loop[to], VectorMath::Clamp01(t));
}

float LoopNearestArc(const SerpentChaseRuntime& chase, Vec3 point) {
    const size_t n = chase.loop.size();
    float best = 0.0f;
    float bestDistance = -1.0f;
    for (size_t i = 0; i < n; ++i) {
        const Vec3 a = chase.loop[i];
        const Vec3 ab = Difference(chase.loop[(i + 1) % n], a);
        const float length2 = Dot(ab, ab);
        const float t = length2 > kTiny ? VectorMath::Clamp01(Dot(Difference(point, a), ab) / length2) : 0.0f;
        const Vec3 nearest = Add(a, Scale(ab, t));
        const Vec3 gap = Difference(point, nearest);
        const float distance2 = Dot(gap, gap);
        if (bestDistance < 0.0f || distance2 < bestDistance) {
            bestDistance = distance2;
            best = chase.loopArc[i] + t * std::sqrt(length2);
        }
    }
    return best;
}

Vec3 BodyPoint(const SerpentState& state, float arc) {
    if (state.spineCount == 0)
        return state.headPosition;
    float walked = 0.0f;
    for (size_t i = 1; i < state.spineCount; ++i) {
        const Vec3 a = state.spine[i - 1].position;
        const Vec3 b = state.spine[i].position;
        const float length = Length(Difference(b, a));
        if (walked + length >= arc)
            return Lerp(a, b, length > kTiny ? VectorMath::Clamp01((arc - walked) / length) : 0.0f);
        walked += length;
    }
    return state.spine[state.spineCount - 1].position;
}

} // namespace Project_TD2_2::SerpentMotion
