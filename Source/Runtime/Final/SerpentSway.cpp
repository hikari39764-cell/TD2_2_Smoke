#include "SerpentSway.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "../Common/GameLog.h"
#include "../Common/TraceInterval.h"
#include "../Common/VectorMath.h"

namespace Project_TD2_2::SerpentSway {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;
using VectorMath::Add;
using VectorMath::Clamp01;
using VectorMath::Cross;
using VectorMath::Difference;
using VectorMath::Dot;
using VectorMath::Length;
using VectorMath::Lerp;
using VectorMath::Normalize;
using VectorMath::Scale;
using VectorMath::Smoothstep;

constexpr Vec3 kUp{0.0f, 1.0f, 0.0f};
constexpr float kTiny = 1e-4f;
constexpr float kGravity = 9.81f;
// 戦いに入ってから、波と見る向きを入れ切るまでの秒（入りの演出の終わりの体から跳ばない）。
constexpr float kFadeInSeconds = 1.5f;
// 縦の波の位相のずれ（横の波と山を揃えず、体がゆるくねじれて見える）。
constexpr float kUpPhase = 1.6f;
// 波の位相を戻す周期（2π の倍数。押し出しは位相の 2 倍を使うので、どちらも続いたまま）。
constexpr float kPhaseWrap = VectorMath::kTau * 64.0f;
// 押し出しの形 ((1 − cos 2φ)/2)² の平均。伸びの平均を 0 にする。
constexpr float kSurgeMean = 0.375f;
// 体の曲がり（傾きに使う）を測る、前後の長さ (m)。外周の内外のうねり（1 周期 70 m ほど）をならし、外周を回る
// 大きな曲がりだけで傾ける（うねりのたびに左右へ揺れない）。
constexpr float kBendMeters = 35.0f;
// のけぞり：頭が反る速さ（秒）、波の山の半分の長さ (m)、尾に着いた時の強さ（首の所に対する割合）、反る向きの
// 撃った側から離れる分（上 1 に対して）。
constexpr float kRecoilRise = 0.08f;
constexpr float kRecoilHalfWidth = 16.0f;
constexpr float kRecoilTailShare = 0.5f;
constexpr float kRecoilAwayShare = 0.6f;

// 単位方向 to を、単位方向 from から最大 maxAngle（rad）の中へ収める。
Vec3 Limit(Vec3 from, Vec3 to, float maxAngle) {
    const float angle = std::acos(std::clamp(Dot(from, to), -1.0f, 1.0f));
    if (angle <= maxAngle || angle <= kTiny)
        return to;
    return VectorMath::TurnToward(from, to, maxAngle / angle);
}

// 単位方向 from を、to の方へ angle（rad）だけ回す（間の角を超えない）。
Vec3 Tilt(Vec3 from, Vec3 to, float angle) {
    const float between = std::acos(std::clamp(Dot(from, to), -1.0f, 1.0f));
    if (between <= kTiny || angle <= 0.0f)
        return from;
    return VectorMath::TurnToward(from, to, std::min(angle / between, 1.0f));
}

// 世界の上を、横の加速度 lean（水平）の向きへ傾けた上の向き。
Vec3 BankedUp(const Serpent& serpent, Vec3 lean) {
    const float strength = Length(lean);
    if (strength <= kTiny)
        return kUp;
    const float limit = serpent.swayBankMaxDegrees * VectorMath::kRadiansPerDegree;
    const float angle = std::min(std::atan(strength / kGravity) * std::max(serpent.swayBankScale, 0.0f), limit);
    return Normalize(Add(Scale(kUp, std::cos(angle)), Scale(lean, std::sin(angle) / strength)), kUp);
}

// 前の向き forward と直角になるように up を直す。
Vec3 Upright(Vec3 up, Vec3 forward) {
    const Vec3 fallback = std::fabs(forward.y) < 0.9f ? kUp : Vec3{0.0f, 0.0f, 1.0f};
    const Vec3 flat = Difference(up, Scale(forward, Dot(up, forward)));
    return Normalize(flat, Normalize(Difference(fallback, Scale(forward, Dot(fallback, forward))), kUp));
}

float RecoilEnvelope(const Serpent& serpent) {
    const float t = serpent.sway.recoilSeconds;
    if (t < 0.0f)
        return 0.0f;
    return Smoothstep(t / kRecoilRise) * (1.0f - Smoothstep(t / std::max(serpent.swayRecoilSeconds, 0.1f)));
}

// 頭の見る向きと上の向きを書く。
void Face(Serpent& serpent, Vec3 travel, bool watch, Vec3 lookAt, float fade, float dt) {
    SerpentSwayRuntime& sway = serpent.sway;
    SerpentState& state = serpent.state;
    const Vec3 forward = Normalize(state.headForward, sway.face);
    const float maxAngle = serpent.swayFaceMaxDegrees * VectorMath::kRadiansPerDegree * fade;
    Vec3 target = Normalize(travel, forward);
    if (watch)
        target = Normalize(Difference(lookAt, state.headPosition), target);
    target = Limit(forward, target, maxAngle);
    sway.face = Normalize(VectorMath::TurnToward(sway.face, target, VectorMath::ExpFollow(dt, serpent.swayFaceSeconds)),
                          forward);
    sway.face = Limit(forward, sway.face, maxAngle);
    // 傾き：ふだん見る向き travel（外周の先。うねりでもプレイヤーを見ても振れない）の曲がりから、横の加速度
    // （曲がる内側へ。水平だけ）を出してならす。
    const Vec3 along = Normalize(travel, forward);
    Vec3 turn = Scale(Difference(along, sway.lastForward), sway.cruiseSpeed / std::max(dt, kTiny));
    turn.y = 0.0f;
    sway.lastForward = along;
    sway.lean = VectorMath::Lerp(sway.lean, turn, VectorMath::ExpFollow(dt, serpent.swayBankSeconds));
    // のけぞり：撃った側から離れる上の向きへ反る。
    Vec3 face = sway.face;
    const float recoil = RecoilEnvelope(serpent);
    if (recoil > 0.0f) {
        const Vec3 back = Normalize(Add(kUp, Scale(sway.recoilAway, kRecoilAwayShare)), kUp);
        face = Tilt(face, back, serpent.swayRecoilDegrees * VectorMath::kRadiansPerDegree * recoil);
    }
    state.faceForward = face;
    state.faceUp = Upright(BankedUp(serpent, Scale(sway.lean, fade)), face);
    state.faceOwn = true;
}

// 背骨の点に、体を伝う波とのけぞりの波を重ねる（[0] は頭なので動かさない）。
void Bend(Serpent& serpent, float fade) {
    SerpentSwayRuntime& sway = serpent.sway;
    SerpentState& state = serpent.state;
    const size_t count = state.spineCount;
    sway.widest = 0.0f;
    if (count < 3)
        return;
    std::array<Vec3, kSerpentSpineCapacity> base{};
    std::array<float, kSerpentSpineCapacity> arcs{};
    for (size_t i = 0; i < count; ++i) {
        base[i] = state.spine[i].position;
        arcs[i] = i == 0 ? 0.0f : arcs[i - 1] + Length(Difference(base[i], base[i - 1]));
    }
    const float length = std::max(arcs[count - 1], 1.0f);
    const size_t reach = std::max<size_t>(
        1, static_cast<size_t>(kBendMeters * static_cast<float>(count - 1) / length + 0.5f));
    const float neck = std::max(serpent.swayNeckMeters, 0.0f);
    const float k = VectorMath::kTau / std::max(serpent.swayWavelength, 1.0f);
    const float pace = sway.cruiseSpeed;
    // 進む向き（尾から頭へ）：前後の点から。
    const auto motion = [&](size_t i) {
        const size_t front = i > 0 ? i - 1 : 0;
        const size_t back = std::min(i + 1, count - 1);
        return Normalize(Difference(base[front], base[back]), state.headForward);
    };
    // のけぞりの波の山の所と強さ。
    const float recoilTime = sway.recoilSeconds;
    const float front = recoilTime >= 0.0f ? 0.5f * neck + std::max(serpent.swayRecoilSpeed, 1.0f) * recoilTime : -1.0e6f;
    const float recoilMeters =
        std::max(serpent.swayRecoilMeters, 0.0f) * Lerp(1.0f, kRecoilTailShare, Clamp01(front / length));
    const Vec3 recoilDirection = Normalize(Add(kUp, Scale(sway.recoilAway, kRecoilAwayShare)), kUp);

    for (size_t i = 1; i < count; ++i) {
        const float s = arcs[i];
        const Vec3 m = motion(i);
        // 体の曲がりから、その所の横の加速度（曲がる内側へ）を出し、波の向きを内側へ傾ける。
        const size_t a = i > reach ? i - reach : 0;
        const size_t b = std::min(i + reach, count - 1);
        const float span = std::max(arcs[b] - arcs[a], kTiny);
        Vec3 bend = Scale(Difference(motion(a), motion(b)), pace * pace / span);
        bend.y = 0.0f;
        const Vec3 up = Upright(BankedUp(serpent, Scale(bend, fade)), m);
        const Vec3 side = Normalize(Cross(up, m), Vec3{1.0f, 0.0f, 0.0f});
        const float ramp = Smoothstep((s - neck) / std::max(neck, 1.0f));
        const float grow = Lerp(Clamp01(serpent.swayHeadShare), 1.0f, Clamp01(s / length)) * ramp * fade;
        const float wave = k * s - sway.wavePhase;
        Vec3 offset = Add(Scale(side, serpent.swaySideMeters * grow * std::sin(wave)),
                          Scale(up, serpent.swayUpMeters * grow * std::sin(wave + kUpPhase)));
        const float gap = (s - front) / kRecoilHalfWidth;
        if (std::fabs(gap) < 1.0f) {
            const float bump = std::cos(0.5f * VectorMath::kPi * gap);
            const float neckIn = Smoothstep(s / std::max(0.5f * neck, 1.0f));
            offset = Add(offset, Scale(recoilDirection, recoilMeters * bump * bump * neckIn));
        }
        state.spine[i].position = Add(base[i], offset);
        sway.widest = std::max(sway.widest, Length(offset));
    }
}

} // namespace

void Begin(Serpent& serpent) {
    SerpentSwayRuntime& sway = serpent.sway;
    const SerpentState& state = serpent.state;
    sway = {};
    sway.cruiseSpeed = std::min(state.speed, serpent.swayMaxSpeed);
    sway.face = Normalize(state.headForward, Vec3{0.0f, 0.0f, 1.0f});
    sway.lastForward = sway.face;
}

float CircleSpeed(Serpent& serpent, float target, float dt) {
    SerpentSwayRuntime& sway = serpent.sway;
    const float top = std::max(serpent.swayMaxSpeed, 0.0f);
    const float change = std::max(0.0f, serpent.arenaAcceleration) * dt;
    sway.cruiseSpeed = std::max(0.0f, sway.cruiseSpeed + std::clamp(std::min(target, top) - sway.cruiseSpeed,
                                                                    -change, change));
    const float push = 0.5f - 0.5f * std::cos(2.0f * sway.wavePhase);
    const float surge = (push * push - kSurgeMean) / (1.0f - kSurgeMean);
    const float fade = Smoothstep(sway.seconds / kFadeInSeconds);
    return std::min(sway.cruiseSpeed * (1.0f + Clamp01(serpent.swaySurgeShare) * surge * fade), top);
}

void Follow(Serpent& serpent) { serpent.sway.cruiseSpeed = serpent.state.speed; }

void Kick(Serpent& serpent, Vec3 from) {
    SerpentSwayRuntime& sway = serpent.sway;
    const Vec3 head = serpent.state.headPosition;
    const Vec3 away{head.x - from.x, 0.0f, head.z - from.z};
    sway.recoilAway = Normalize(away, Normalize({serpent.state.headForward.x, 0.0f, serpent.state.headForward.z},
                                                Vec3{0.0f, 0.0f, 1.0f}));
    sway.recoilSeconds = 0.0f;
}

void Apply(Serpent& serpent, Vec3 travel, bool watch, Vec3 lookAt, float dt) {
    SerpentSwayRuntime& sway = serpent.sway;
    SerpentState& state = serpent.state;
    sway.seconds += dt;
    const float fade = Smoothstep(sway.seconds / kFadeInSeconds);
    // 波の位相：巡航の速さ ÷ swaySlip の速さで尾へ流れる（止まっていても swayIdleSpeed で流れる）。
    const float waveSpeed =
        std::max(serpent.swayIdleSpeed, sway.cruiseSpeed / std::max(serpent.swaySlip, 0.05f));
    sway.wavePhase = std::fmod(
        sway.wavePhase + VectorMath::kTau * waveSpeed / std::max(serpent.swayWavelength, 1.0f) * dt, kPhaseWrap);
    // のけぞり：波が尾を過ぎ、頭が戻ったら終える。
    if (sway.recoilSeconds >= 0.0f) {
        sway.recoilSeconds += dt;
        const float through =
            (state.bodyLength + kRecoilHalfWidth) / std::max(serpent.swayRecoilSpeed, 1.0f);
        if (sway.recoilSeconds > std::max(serpent.swayRecoilSeconds, through))
            sway.recoilSeconds = -1.0f;
    }
    Face(serpent, travel, watch, lookAt, fade, dt);
    Bend(serpent, fade);
}

void Trace(const Serpent& serpent, uint64_t tick) {
    if (!TraceInterval::Due(serpent.traceEveryFrames, tick))
        return;
    const SerpentSwayRuntime& sway = serpent.sway;
    const SerpentState& state = serpent.state;
    const Vec3 forward = Normalize(state.headForward, Vec3{0.0f, 0.0f, 1.0f});
    const float faceOff =
        std::acos(std::clamp(Dot(forward, FaceForward(state)), -1.0f, 1.0f)) / VectorMath::kRadiansPerDegree;
    // 傾き（見る向きの周りの回り。のけぞりの反りは入れない）。
    const Vec3 face = Normalize(FaceForward(state), forward);
    const float bank =
        std::acos(std::clamp(Dot(FaceUp(state), Upright(kUp, face)), -1.0f, 1.0f)) / VectorMath::kRadiansPerDegree;
    GameLog::InfoBounded<256>(
        "Serpent",
        "SwayTrace tick=%llu speed=%.2f cruise=%.2f phase=%.3f faceOff=%.1f bank=%.1f lean=%.2f widest=%.2f "
        "recoil=%.2f",
        static_cast<unsigned long long>(tick), static_cast<double>(state.speed),
        static_cast<double>(sway.cruiseSpeed), static_cast<double>(sway.wavePhase), static_cast<double>(faceOff),
        static_cast<double>(bank), static_cast<double>(Length(sway.lean)), static_cast<double>(sway.widest),
        static_cast<double>(sway.recoilSeconds));
}

} // namespace Project_TD2_2::SerpentSway
