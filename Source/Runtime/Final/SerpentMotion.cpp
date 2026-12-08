#include "SerpentMotion.h"

#include <algorithm>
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

// 背骨：頭 → 記録の新しい順の折れ線を、頭から間ごとに取り直す。長さの上限で切り、尾の端は上限ちょうどに置く。
void BuildSpine(Serpent& serpent) {
    SerpentState& state = serpent.state;
    const SerpentTrail& trail = serpent.trail;
    const float cap = std::max(0.0f, serpent.lengthCap);
    const float spacing = SpineSpacing(serpent);
    state.spine[0] = {state.headPosition, 0.0f};
    size_t count = 1;
    float walked = 0.0f;
    float nextArc = spacing;
    Vec3 a = state.headPosition;
    float aAge = 0.0f;
    bool capped = false;
    for (size_t i = 0; i < trail.count && !capped; ++i) {
        const SerpentTrailPoint& point = Newest(trail, i);
        const float bAge = std::max(0.0f, serpent.clock - point.time);
        const float length = Length(Difference(point.position, a));
        const float end = std::min(walked + length, cap);
        while (count < kSerpentSpineCapacity && nextArc <= end) {
            const float t = length > kTiny ? (nextArc - walked) / length : 1.0f;
            state.spine[count++] = {Lerp(a, point.position, t), Lerp(aAge, bAge, t)};
            nextArc += spacing;
        }
        if (walked + length >= cap) {
            // 上限はこの区間の中：尾の端を上限ちょうどに置く。
            const float t = length > kTiny ? (cap - walked) / length : 1.0f;
            a = Lerp(a, point.position, t);
            aAge = Lerp(aAge, bAge, t);
            walked = cap;
            capped = true;
            break;
        }
        walked += length;
        a = point.position;
        aAge = bAge;
    }
    // 尾の端（上限か、記録の最も古い点）を、最後に取った点から離れていれば足す。
    if (count < kSerpentSpineCapacity && walked - (nextArc - spacing) > kTailMinShare * spacing)
        state.spine[count++] = {a, aAge};
    state.spineCount = count;
    state.bodyLength = walked;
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

// 単位方向 from を to へ、最大 maxAngle（ラジアン）だけ回す。
Vec3 RotateToward(Vec3 from, Vec3 to, float maxAngle) {
    const float angle = std::acos(std::clamp(Dot(from, to), -1.0f, 1.0f));
    if (angle <= maxAngle || angle <= kTiny)
        return to;
    return VectorMath::TurnToward(from, to, maxAngle / angle);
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
    SerpentState& state = serpent.state;
    state.spineCount = 1;
    state.spine[0] = {state.headPosition, 0.0f};
    state.bodyLength = 0.0f;
}

void SetHead(Serpent& serpent, Vec3 position, Vec3 velocity, float dt) {
    SerpentState& state = serpent.state;
    const float speed = Length(velocity);
    const Vec3 previous = state.headForward;
    const Vec3 forward = speed > kTiny ? Scale(velocity, 1.0f / speed) : previous;
    state.headUp = CarryUp(serpent, state.headUp, previous, forward, dt);
    state.headForward = forward;
    state.headPosition = position;
    state.speed = speed;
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
    const Vec3 forward = RotateToward(state.headForward, wanted, turn);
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

float BodyNearestArc(const SerpentState& state, Vec3 point) {
    float best = 0.0f;
    float bestDistance = -1.0f;
    float walked = 0.0f;
    for (size_t i = 1; i < state.spineCount; ++i) {
        const Vec3 a = state.spine[i - 1].position;
        const Vec3 ab = Difference(state.spine[i].position, a);
        const float length2 = Dot(ab, ab);
        const float t = length2 > kTiny ? VectorMath::Clamp01(Dot(Difference(point, a), ab) / length2) : 0.0f;
        const Vec3 gap = Difference(point, Add(a, Scale(ab, t)));
        const float distance2 = Dot(gap, gap);
        const float length = std::sqrt(length2);
        if (bestDistance < 0.0f || distance2 < bestDistance) {
            bestDistance = distance2;
            best = walked + t * length;
        }
        walked += length;
    }
    return best;
}

} // namespace Project_TD2_2::SerpentMotion
