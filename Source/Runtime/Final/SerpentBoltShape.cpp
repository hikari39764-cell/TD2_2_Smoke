#include <algorithm>
#include <array>
#include <cmath>

#include "../Common/VectorMath.h"
#include "SerpentBodyShape.h"
#include "SerpentHash.h"

namespace Project_TD2_2 {
namespace {

using VectorMath::Add;
using VectorMath::Clamp01;
using VectorMath::Cross;
using VectorMath::Difference;
using VectorMath::Length;
using VectorMath::Lerp;
using VectorMath::Normalize;
using VectorMath::Scale;
using VectorMath::Vec3;

// 折れ線の点の数：本線、枝 1 本、落ちた所で弾ける放電 1 本、予兆の火花 1 本。
constexpr size_t kMainPoints = 28;
constexpr size_t kBranchPoints = 7;
constexpr size_t kBurstPoints = 5;
constexpr size_t kSparkPoints = 4;
// 落ちた所で弾ける放電の数と、予兆で落ちる所に集まる火花の数。
constexpr uint32_t kBurstArcs = 7u;
constexpr uint32_t kSparkArcs = 4u;
// 予兆の放電が伸びる段の数（雷は段々に伸びる）と、またたきの速さ（回/秒）。
constexpr float kLeaderSteps = 14.0f;
constexpr float kLeaderFlicker = 30.0f;
constexpr float kStrikeFlicker = 50.0f;
constexpr float kFadeFlicker = 40.0f;
// 本線の折れ曲がりの波：区切りの数と強さ（粗い順）。
constexpr std::array<float, 3> kJagKnots{3.0f, 8.0f, 19.0f};
constexpr std::array<float, 3> kJagAmounts{1.0f, 0.42f, 0.2f};
// 枝・弾ける放電・火花の、本線に対する幅と明るさ。
constexpr float kBranchWidth = 0.42f;
constexpr float kBranchLight = 0.35f;
constexpr float kBurstWidth = 0.5f;
constexpr float kBurstLight = 0.6f;
// 残る光で、枝が見えている間（残りの割合がこれより上）。
constexpr float kBranchFadeFrom = 0.6f;
constexpr float kPi = 3.14159265f;

using SerpentHash::Mix;
using SerpentHash::Signed;
using SerpentHash::Unit;

Vec3 RandomDirection(uint32_t seed) { return SerpentHash::Direction(seed); }

// 向きに直角な 2 本の軸。
void Basis(Vec3 direction, Vec3& u, Vec3& v) {
    u = Normalize(Cross(direction, std::fabs(direction.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f}),
                  Vec3{1.0f, 0.0f, 0.0f});
    v = Cross(direction, u);
}

// from から to への折れ線（両端は動かさない）。折れ曲がりは、線に直角な面の中で、粗い波と細かい波を重ねる。
template <size_t N>
void Jagged(Vec3 from, Vec3 to, float jag, uint32_t seed, std::array<Vec3, N>& points) {
    const Vec3 span = Difference(to, from);
    const float length = Length(span);
    Vec3 u;
    Vec3 v;
    Basis(Normalize(span, Vec3{0.0f, -1.0f, 0.0f}), u, v);
    for (size_t index = 0; index < N; ++index) {
        const float t = static_cast<float>(index) / static_cast<float>(N - 1);
        float x = 0.0f;
        float y = 0.0f;
        for (size_t wave = 0; wave < kJagKnots.size(); ++wave) {
            const float at = t * kJagKnots[wave];
            const float knot = std::floor(at);
            const float blend = at - knot;
            const uint32_t a = Mix(seed, static_cast<uint32_t>(wave) * 131u + static_cast<uint32_t>(knot));
            const uint32_t b = Mix(seed, static_cast<uint32_t>(wave) * 131u + static_cast<uint32_t>(knot) + 1u);
            x += kJagAmounts[wave] * Lerp(Signed(Mix(a, 3u)), Signed(Mix(b, 3u)), blend);
            y += kJagAmounts[wave] * Lerp(Signed(Mix(a, 5u)), Signed(Mix(b, 5u)), blend);
        }
        const float pin = std::pow(std::sin(kPi * t), 0.6f);
        points[index] = Add(Lerp(from, to, t), Scale(Add(Scale(u, x), Scale(v, y)), length * jag * pin));
    }
}

// 折れ線を足す。幅と明るさは、始めから終わりへ変える。枠に収まらなければ足さない。
void Append(SerpentBodyFrame& out, const Vec3* points, size_t count, float widthFrom, float widthTo, Vec3 light,
            float lightTo) {
    if (count < 2 || out.boltPointCount + count > kSerpentBoltPointCapacity)
        return;
    for (size_t index = 0; index < count; ++index) {
        const float t = static_cast<float>(index) / static_cast<float>(count - 1);
        SerpentBoltPoint& point = out.boltPoints[out.boltPointCount++];
        point.position[0] = points[index].x;
        point.position[1] = points[index].y;
        point.position[2] = points[index].z;
        point.width = Lerp(widthFrom, widthTo, t);
        const float scale = Lerp(1.0f, lightTo, t);
        point.light[0] = light.x * scale;
        point.light[1] = light.y * scale;
        point.light[2] = light.z * scale;
        point.linked = index + 1 < count ? 1.0f : 0.0f;
    }
}

// 時間で変わるまたたき（low〜1）。
float Flicker(uint32_t seed, float seconds, float rate, float low) {
    return Lerp(low, 1.0f, Unit(Mix(seed, static_cast<uint32_t>(std::max(seconds, 0.0f) * rate) + 77u)));
}

// 予兆：体から落ちる所へ、細い放電が段々に伸びる。落ちる所には火花が集まって強くなる。
void AddCharge(const SerpentBolt& bolt, const SerpentLook& look, Vec3 color, SerpentBodyFrame& out) {
    const float progress = Clamp01(bolt.phaseSeconds / std::max(bolt.phaseLength, 0.01f));
    std::array<Vec3, kMainPoints> path{};
    Jagged(bolt.origin, bolt.target, look.boltJag, bolt.serial, path);
    // 伸びた所まで（段々に）。先端の点は区間の途中に置く。
    const float grown = std::min(std::floor(std::pow(progress, 0.8f) * kLeaderSteps + 1.0f) / kLeaderSteps, 1.0f);
    const float reach = grown * static_cast<float>(kMainPoints - 1);
    const size_t whole = std::min(static_cast<size_t>(reach), kMainPoints - 2);
    path[whole + 1] = Lerp(path[whole], path[whole + 1], Clamp01(reach - static_cast<float>(whole)));
    const float flicker = Flicker(bolt.serial, bolt.phaseSeconds, kLeaderFlicker, 0.55f);
    const Vec3 light = Scale(color, look.boltLeaderIntensity * flicker);
    // 先端ほど明るい。
    Append(out, path.data(), whole + 2, look.boltLeaderWidth, look.boltLeaderWidth * 1.6f, Scale(light, 0.45f), 3.2f);

    // 落ちる所の火花：まわりから中心へ集まる短い放電。時間で形を変え、進むほど強く、小さくまとまる。
    const uint32_t tick = static_cast<uint32_t>(bolt.phaseSeconds * 20.0f);
    const float gather = std::max(bolt.radius, 0.5f) * Lerp(1.3f, 0.55f, progress);
    const Vec3 sparkLight = Scale(color, look.boltLeaderIntensity * (0.3f + 1.4f * progress * progress));
    for (uint32_t arc = 0u; arc < kSparkArcs; ++arc) {
        const uint32_t seed = Mix(Mix(bolt.serial, tick), arc + 11u);
        const Vec3 from = Add(bolt.target, Scale(RandomDirection(seed), gather * Lerp(0.6f, 1.0f, Unit(Mix(seed, 9u)))));
        std::array<Vec3, kSparkPoints> spark{};
        Jagged(from, bolt.target, 0.22f, seed, spark);
        Append(out, spark.data(), spark.size(), look.boltLeaderWidth * 0.7f, look.boltLeaderWidth, sparkLight, 1.4f);
    }
}

// 落ちた瞬間と残る光：太い本線、枝、落ちた所で弾ける放電。strength は残り方（1 が落ちた瞬間）。gain は幅と明るさの倍率。
void AddStrike(const SerpentBolt& bolt, const SerpentLook& look, Vec3 color, float strength, bool striking, float gain,
               SerpentBodyFrame& out) {
    std::array<Vec3, kMainPoints> path{};
    Jagged(bolt.origin, bolt.target, look.boltJag, bolt.serial, path);
    const float flicker = striking ? Flicker(bolt.serial, bolt.phaseSeconds, kStrikeFlicker, 0.75f)
                                   : Flicker(bolt.serial, bolt.phaseSeconds, kFadeFlicker, 0.4f);
    const float width = look.boltWidth * gain * (striking ? 1.0f : 0.35f + 0.65f * strength);
    const Vec3 light = Scale(color, look.boltIntensity * gain * strength * strength * flicker);
    Append(out, path.data(), path.size(), width, width, light, 1.0f);

    const float branchStrength = striking ? 1.0f : Clamp01((strength - kBranchFadeFrom) / (1.0f - kBranchFadeFrom));
    if (branchStrength <= 0.0f)
        return;
    const Vec3 axis = Normalize(Difference(bolt.target, bolt.origin), Vec3{0.0f, -1.0f, 0.0f});
    const float length = Length(Difference(bolt.target, bolt.origin));
    const uint32_t branches = static_cast<uint32_t>(std::clamp(look.boltBranches, 0, 6));
    for (uint32_t branch = 0u; branch < branches; ++branch) {
        const uint32_t seed = Mix(bolt.serial, branch + 101u);
        // 本線の途中から、進む向きと横の間へ出る。
        const size_t start = 3u + static_cast<size_t>(Unit(Mix(seed, 1u)) * static_cast<float>(kMainPoints - 9));
        const Vec3 away = Normalize(Add(Scale(axis, 0.6f), RandomDirection(Mix(seed, 2u))), axis);
        const Vec3 end = Add(path[start], Scale(away, length * Lerp(0.08f, 0.2f, Unit(Mix(seed, 3u)))));
        std::array<Vec3, kBranchPoints> points{};
        Jagged(path[start], end, 0.16f, seed, points);
        // 根元は動かさない（Jagged は両端を止める）。先へ行くほど細く暗い。
        Append(out, points.data(), points.size(), width * kBranchWidth, width * kBranchWidth * 0.3f,
               Scale(light, kBranchLight * branchStrength), 0.3f);
    }
    if (!striking)
        return;
    // 落ちた所で弾ける放電（当たる半径まで届く）。
    for (uint32_t arc = 0u; arc < kBurstArcs; ++arc) {
        const uint32_t seed = Mix(bolt.serial, arc + 301u);
        const Vec3 end =
            Add(bolt.target, Scale(RandomDirection(seed), std::max(bolt.radius, 0.5f) * Lerp(0.7f, 1.1f, Unit(Mix(seed, 4u)))));
        std::array<Vec3, kBurstPoints> points{};
        Jagged(bolt.target, end, 0.2f, seed, points);
        Append(out, points.data(), points.size(), width * kBurstWidth, width * kBurstWidth * 0.25f,
               Scale(light, kBurstLight), 0.25f);
    }
}

} // namespace

void SerpentBoltShape::Build(const SerpentState& serpent, const SerpentLook& look, SerpentBodyFrame& out) {
    out.boltShape[0] = std::max(look.boltHalo, 1.0f);
    out.boltShape[1] = 0.9f;
    out.boltShape[2] = look.boltHaloStrength;
    out.boltShape[3] = 0.3f;
    if (!look.lookEnabled || serpent.mode == SerpentMode::Hidden)
        return;
    for (const SerpentBolt& bolt : serpent.bolts)
        Add(bolt, look, 1.0f, out);
}

void SerpentBoltShape::Add(const SerpentBolt& bolt, const SerpentLook& look, float gain, SerpentBodyFrame& out) {
    const Vec3 color{look.boltColor.r, look.boltColor.g, look.boltColor.b};
    switch (bolt.phase) {
    case SerpentBoltPhase::Charge: AddCharge(bolt, look, color, out); break;
    case SerpentBoltPhase::Strike: AddStrike(bolt, look, color, 1.0f, true, gain, out); break;
    case SerpentBoltPhase::Fade:
        AddStrike(bolt, look, color, 1.0f - Clamp01(bolt.phaseSeconds / std::max(bolt.phaseLength, 0.01f)), false, gain,
                  out);
        break;
    default: break;
    }
}

void SerpentBoltShape::AddLine(const HIKARI::GameProjectFloat3* points, size_t count, float widthFrom, float widthTo,
                               HIKARI::GameProjectFloat3 light, float lightTo, SerpentBodyFrame& out) {
    Append(out, points, count, widthFrom, widthTo, light, lightTo);
}

} // namespace Project_TD2_2
