#include "SerpentAbsorb.h"

#include <algorithm>
#include <cmath>

#include "../Common/VectorMath.h"

namespace Project_TD2_2::SerpentAbsorb {
namespace {

using namespace VectorMath;

// 渦の道と、つなぎを刻む数。
constexpr int kFunnelSteps = 64;
constexpr int kBridgeSteps = 24;
// 渦の道の形：口からの距離の伸び方と、半径の広がり方（刻みの割合に対する指数）。
constexpr float kFunnelReachPower = 1.15f;
constexpr float kFunnelWidenPower = 1.5f;
// つなぎの曲線の張り（両端の間の長さに対する倍率）。
constexpr float kBridgeTension = 0.6f;
// もがきが立ち上がる秒と、渦の手前でもがきを収める長さ (m。渦の中では振らない)。
constexpr float kThrashRiseSeconds = 0.8f;
constexpr float kThrashCalmMeters = 18.0f;
// もがきの縦の振れ（横の振れに対する割合）と、その波の速さの比。尾へ向かって振れを収める指数。
constexpr float kThrashLift = 0.45f;
constexpr float kThrashLiftRate = 1.37f;
constexpr float kThrashTailPower = 0.7f;
// もがきの振れ幅の倍率：こらえている間と、一気に引かれている間。こらえている間の体の太さ（倍率）。
constexpr float kThrashHold = 1.5f;
constexpr float kThrashTaut = 0.2f;
constexpr float kHoldSwell = 1.06f;
// 1 回の引きのうち、こらえている間に滑る割合と、尾が捕まる段の引きの強さ（見た目へ渡す 0〜1）。
constexpr float kYankCreep = 0.06f;
constexpr float kCatchSurge = 0.6f;
// 背骨の点の年齢を決める時の、速さの下限 (m/秒)。
constexpr float kAgeSpeed = 10.0f;
// 頭が口までこの長さに来たら、入りきったとする (m)。
constexpr float kDoneMeters = 0.75f;
constexpr float kTiny = 1.0e-4f;

void Push(SerpentAbsorbRuntime& absorb, Vec3 point) {
    if (absorb.points.empty()) {
        absorb.arcs.push_back(0.0f);
    } else {
        const float step = Length(Difference(point, absorb.points.back()));
        if (step < 0.02f)
            return;
        absorb.arcs.push_back(absorb.arcs.back() + step);
    }
    absorb.points.push_back(point);
    absorb.total = absorb.arcs.back();
}

// 口から arc (m) の所（点の間は直線）。
Vec3 At(const SerpentAbsorbRuntime& absorb, float arc) {
    const size_t count = absorb.points.size();
    if (count == 0)
        return {};
    if (count == 1 || arc <= 0.0f)
        return absorb.points.front();
    if (arc >= absorb.total)
        return absorb.points.back();
    const auto upper = std::upper_bound(absorb.arcs.begin(), absorb.arcs.end(), arc);
    const size_t index = std::clamp(static_cast<size_t>(upper - absorb.arcs.begin()), size_t{1}, count - 1);
    const float from = absorb.arcs[index - 1];
    const float span = std::max(absorb.arcs[index] - from, kTiny);
    return Lerp(absorb.points[index - 1], absorb.points[index], Clamp01((arc - from) / span));
}

// 始めてから seconds 秒の時に、頭が口の方へ滑った長さ (m)。捕まる段：尾の先が渦を回って口に届くまで（始めと終わりで
// 止まる。届いた所で一度こらえる）。引き込む段：そこから体の長さだけ、だんだん速く。
float Slid(const Serpent& serpent, const SerpentAbsorbRuntime& absorb, float seconds, float& surge) {
    const float approach = std::max(absorb.startArc - absorb.length, 0.0f);
    const float catchSeconds = std::max(serpent.absorbCatchSeconds, 0.05f);
    if (seconds < catchSeconds) {
        const float u = seconds / catchSeconds;
        surge = kCatchSurge * 4.0f * u * (1.0f - u);
        return approach * Smootherstep(u);
    }
    // 引き込む段：何度かに分けて、強く引く。1 回ごとに、こらえる間（ほとんど進まない）と、一気に引かれる間が
    // あり、後の回ほど長く引かれる。
    const float pull = Clamp01((seconds - catchSeconds) / std::max(serpent.absorbSeconds, 0.1f));
    const int yanks = std::max(serpent.absorbYanks, 1);
    const float growth = std::max(serpent.absorbYankGrowth, 0.0f);
    const float hold = std::clamp(serpent.absorbYankHold, 0.0f, 0.9f);
    const int slot = std::min(static_cast<int>(pull * static_cast<float>(yanks)), yanks - 1);
    const float u = pull * static_cast<float>(yanks) - static_cast<float>(slot);
    // 回ごとの長さの重みは 1 + growth × 回の番号。全部の和と、この回より前の和。
    const auto weightSum = [&](int count) {
        return static_cast<float>(count) + growth * 0.5f * static_cast<float>(count * (count - 1));
    };
    const float weight = 1.0f + growth * static_cast<float>(slot);
    float local = 1.0f;
    surge = 0.0f;
    if (pull < 1.0f) {
        if (u < hold) {
            local = kYankCreep * (hold > kTiny ? u / hold : 1.0f);
        } else {
            const float v = (u - hold) / (1.0f - hold);
            local = kYankCreep + (1.0f - kYankCreep) * Smoothstep(v);
            surge = 4.0f * v * (1.0f - v);
        }
    }
    return approach + (absorb.startArc - approach) * (weightSum(slot) + weight * local) / weightSum(yanks);
}

// 流体の域を置く所：口と、体の真ん中の間。
Vec3 FieldCenter(const SerpentState& state, Vec3 mouth) {
    const Vec3 middle = state.spineCount > 0 ? state.spine[state.spineCount / 2].position : state.headPosition;
    return Lerp(mouth, middle, 0.5f);
}

} // namespace

void Prepare(Serpent& serpent, Vec3 mouth, Vec3 axis) {
    SerpentState& state = serpent.state;
    state.absorbMouth = mouth;
    state.absorbAxis = Normalize(axis, Vec3{0.0f, 0.0f, 1.0f});
    state.absorbCenter = FieldCenter(state, mouth);
    state.absorbOpen = true;
}

void Begin(Serpent& serpent, Vec3 mouth, Vec3 axis) {
    SerpentState& state = serpent.state;
    SerpentAbsorbRuntime& absorb = serpent.absorb;
    absorb = {};
    const Vec3 out = Normalize(axis, Vec3{0.0f, 0.0f, 1.0f});
    const size_t count = state.spineCount;
    const Vec3 tail = count > 0 ? state.spine[count - 1].position : state.headPosition;
    const Vec3 tailToHead = count > 1 ? Normalize(Difference(state.spine[count - 2].position, tail), out) : out;

    // 渦：口の軸の回りを巻きながら、外へ広がる。いちばん外の点が、尾の先のある側に来るように巻く。
    const Vec3 toTail = Difference(tail, mouth);
    const Vec3 e1 = Normalize(Difference(toTail, Scale(out, Dot(toTail, out))),
                              Normalize(Cross(out, Vec3{0.0f, 1.0f, 0.0f}), Vec3{1.0f, 0.0f, 0.0f}));
    const Vec3 e2 = Cross(out, e1);
    const float turns = std::max(serpent.absorbFunnelTurns, 0.0f);
    const float reach = std::max(serpent.absorbFunnelLength, 0.5f);
    const float outer = std::max(serpent.absorbFunnelRadius, 0.1f);
    Vec3 last = mouth;
    Vec3 before = mouth;
    for (int index = 0; index <= kFunnelSteps; ++index) {
        const float s = static_cast<float>(index) / static_cast<float>(kFunnelSteps);
        const float angle = kTau * turns * (s - 1.0f);
        const float radius = outer * std::pow(s, kFunnelWidenPower);
        const Vec3 point = Add(Add(mouth, Scale(out, reach * std::pow(s, kFunnelReachPower))),
                               Add(Scale(e1, radius * std::cos(angle)), Scale(e2, radius * std::sin(angle))));
        before = last;
        last = point;
        Push(absorb, point);
    }
    absorb.funnelArc = absorb.total;

    // つなぎ：渦のいちばん外の点から、尾の先へ（両端の向きに沿って出入りする曲線）。
    const float gap = Length(Difference(tail, last));
    if (gap > 0.5f) {
        const Vec3 m0 = Scale(Normalize(Difference(last, before), out), gap * kBridgeTension);
        const Vec3 m1 = Scale(tailToHead, gap * kBridgeTension);
        for (int index = 1; index < kBridgeSteps; ++index) {
            const float t = static_cast<float>(index) / static_cast<float>(kBridgeSteps);
            const float t2 = t * t;
            const float t3 = t2 * t;
            Push(absorb, Add(Add(Scale(last, 2.0f * t3 - 3.0f * t2 + 1.0f), Scale(m0, t3 - 2.0f * t2 + t)),
                             Add(Scale(tail, -2.0f * t3 + 3.0f * t2), Scale(m1, t3 - t2))));
        }
    }
    // 始めた時の体：尾の先から頭へ。
    for (size_t index = count; index-- > 0;)
        Push(absorb, state.spine[index].position);
    Push(absorb, state.headPosition);

    absorb.length = std::clamp(state.bodyLength, 1.0f, std::max(absorb.total, 1.0f));
    absorb.startArc = absorb.total;
    absorb.headArc = absorb.total;
    state.mode = SerpentMode::Absorbed;
    state.absorbMouth = mouth;
    state.absorbAxis = out;
    state.absorbProgress = 0.0f;
    // 先に場所を決めてあれば、流体の域は動かさない（中の煙がまるごと付いて来る）。
    if (!state.absorbOpen)
        state.absorbCenter = FieldCenter(state, mouth);
    state.absorbOpen = true;
    state.presence = 1.0f;
    state.charge = 1.0f;
    state.roarSeconds = 0.0f;
}

void Step(Serpent& serpent, float dt) {
    SerpentState& state = serpent.state;
    SerpentAbsorbRuntime& absorb = serpent.absorb;
    if (absorb.done || absorb.points.size() < 2)
        return;
    absorb.seconds += dt;
    const float previous = absorb.headArc;
    float surge = 0.0f;
    const float wanted = absorb.startArc - Slid(serpent, absorb, absorb.seconds, surge);
    state.absorbSurge = surge;
    absorb.headArc = std::clamp(wanted, previous - std::max(serpent.absorbMaxSpeed, 1.0f) * dt, previous);
    const float slide = dt > kTiny ? (previous - absorb.headArc) / dt : 0.0f;

    // 背骨：頭から尾へ、道の上に等しい間で置く。口を過ぎた分の体は無い。
    const float bodyLength = std::min(absorb.length, absorb.headArc);
    const float spacing = std::max(serpent.spineSpacing, absorb.length / static_cast<float>(kSerpentSpineCapacity - 2));
    const float rise = Smoothstep(absorb.seconds / kThrashRiseSeconds);
    const float period = std::max(serpent.absorbThrashSeconds, 0.05f);
    const float wavelength = std::max(serpent.absorbThrashWavelength, 1.0f);
    size_t count = 0;
    const auto place = [&](float arc) {
        const float guideArc = absorb.headArc - arc;
        Vec3 point = At(absorb, guideArc);
        // もがき：頭の側ほど大きく、道に直角に振る。渦の中では振らない（口へまっすぐ巻き込まれる）。
        const float calm = Smoothstep((guideArc - absorb.funnelArc) / kThrashCalmMeters);
        // 一気に引かれている間は、体が張ってまっすぐになる。こらえている間は、大きくもがく。
        const float envelope = serpent.absorbThrashMeters * rise * calm * Lerp(kThrashHold, kThrashTaut, surge) *
                               std::pow(Clamp01(1.0f - arc / std::max(bodyLength, 1.0f)), kThrashTailPower);
        if (envelope > 0.01f) {
            const Vec3 tangent = Normalize(
                Difference(At(absorb, guideArc + 1.0f), At(absorb, std::max(guideArc - 1.0f, 0.0f))), state.absorbAxis);
            const Vec3 sideways = Normalize(Cross(tangent, Vec3{0.0f, 1.0f, 0.0f}), Vec3{1.0f, 0.0f, 0.0f});
            const Vec3 lift = Cross(sideways, tangent);
            const float phase = kTau * (arc / wavelength + absorb.seconds / period);
            point = Add(point, Add(Scale(sideways, envelope * std::sin(phase)),
                                   Scale(lift, envelope * kThrashLift * std::sin(phase * kThrashLiftRate + 1.1f))));
        }
        state.spine[count++] = {point, arc / std::max(slide, kAgeSpeed)};
    };
    for (float arc = 0.0f; arc < bodyLength - 0.25f * spacing && count < kSerpentSpineCapacity - 1; arc += spacing)
        place(arc);
    place(bodyLength);
    state.spineCount = count;
    state.bodyLength = bodyLength;

    // 頭は、外（口から離れる向き）を向いたまま引きずられる。
    const Vec3 forward =
        count > 1 ? Normalize(Difference(state.spine[0].position, state.spine[1].position), state.headForward)
                  : state.headForward;
    state.headPosition = state.spine[0].position;
    state.headForward = forward;
    state.headUp = Normalize(Difference(Vec3{0.0f, 1.0f, 0.0f}, Scale(forward, forward.y)), state.headUp);
    state.speed = slide;
    state.bodySpeed = slide;
    // 口へ近づいたら、絞り込まれて細くなる。
    // 一気に引かれている間は、引き伸ばされて細くなる（こらえている間は、少し太く戻る）。
    state.bodyRadius = serpent.bodyRadius *
                       Lerp(Clamp01(serpent.absorbShrinkScale), 1.0f,
                            Smoothstep(absorb.headArc / std::max(serpent.absorbShrinkMeters, 1.0f))) *
                       Lerp(kHoldSwell, std::clamp(serpent.absorbStretchScale, 0.1f, 1.0f), surge);
    state.absorbProgress = 1.0f - absorb.headArc / std::max(absorb.startArc, 1.0f);
    state.charge = 1.0f;
    if (absorb.headArc <= kDoneMeters) {
        absorb.done = true;
        state.absorbProgress = 1.0f;
        state.absorbSurge = 0.0f;
        state.presence = 0.0f;
    }
}

bool Done(const Serpent& serpent) { return serpent.state.mode == SerpentMode::Absorbed && serpent.absorb.done; }

} // namespace Project_TD2_2::SerpentAbsorb
