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
using VectorMath::Dot;
using VectorMath::Length;
using VectorMath::Lerp;
using VectorMath::Normalize;
using VectorMath::Scale;
using VectorMath::Smoothstep;
using VectorMath::Vec3;

// 折れ線の点の数：本線、枝 1 本、枝の先の小枝 1 本、落ちた所で弾ける放電 1 本、予兆の火花 1 本。
constexpr size_t kMainPoints = 28;
constexpr size_t kBranchPoints = 7;
constexpr size_t kTwigPoints = 5;
constexpr size_t kBurstPoints = 5;
constexpr size_t kSparkPoints = 4;
// 落ちた所で弾ける放電の数、出る所（体の上）で這う放電の数、予兆で落ちる所に集まる火花の数、予兆で体から出る迷い枝の数。
constexpr uint32_t kBurstArcs = 9u;
constexpr uint32_t kRootArcs = 5u;
constexpr uint32_t kSparkArcs = 4u;
constexpr uint32_t kStrayArcs = 3u;
// 予兆の放電が伸びる段の数（雷は段々に伸びる）と、またたきの速さ（回/秒）。
constexpr float kLeaderSteps = 14.0f;
constexpr float kLeaderFlicker = 30.0f;
constexpr float kStrikeFlicker = 60.0f;
constexpr float kFadeFlicker = 45.0f;
// 形を作り直す速さ（回/秒）：雷は同じ道を何度も走り直し、そのたびに細かい折れ曲がりが変わる。
constexpr float kLeaderReshape = 15.0f;
constexpr float kStrikeReshape = 30.0f;
constexpr float kFadeReshape = 20.0f;
// 本線の折れ曲がりの波：区切りの数と強さ（粗い順）。最初の波は雷ごとに決まって動かない（道筋）。残りは走り直すたびに変わる。
constexpr std::array<float, 4> kJagKnots{3.0f, 8.0f, 19.0f, 41.0f};
constexpr std::array<float, 4> kJagAmounts{1.0f, 0.42f, 0.2f, 0.09f};
// 枝・小枝・弾ける放電の、本線に対する幅と明るさ。
constexpr float kBranchWidth = 0.45f;
constexpr float kBranchLight = 0.45f;
constexpr float kTwigWidth = 0.28f;
constexpr float kTwigLight = 0.3f;
constexpr float kBurstWidth = 0.5f;
// 細い雷（島の上の戦い）の、落ちた所で弾ける放電の長さと幅の倍率。
constexpr float kNearBurstScale = 0.55f;
constexpr float kBurstLight = 0.65f;
// 本線に重なる、もう 1 本の道（少しずれて走る影の線）の幅と明るさ。
constexpr float kGhostWidth = 0.55f;
constexpr float kGhostLight = 0.4f;
// 落ちた瞬間の最初の一打ち：この秒の間、幅と明るさを上げる。
constexpr float kFirstFlashSeconds = 0.05f;
constexpr float kFirstFlashGain = 1.7f;
// 残る光の間の打ち直し（戻り雷）：雷ごとに 2〜4 回。打つ所は残りの時間のこの割合の間に散らし、強さは最初から最後へ
// 下げる。長さは残りの時間に対する割合。
constexpr uint32_t kRestrikeMin = 2u;
constexpr uint32_t kRestrikeMax = 4u;
constexpr float kRestrikeFrom = 0.12f;
constexpr float kRestrikeTo = 0.72f;
constexpr float kRestrikeFirstGain = 0.9f;
constexpr float kRestrikeLastGain = 0.38f;
constexpr float kRestrikeLength = 0.08f;
// 残る光で、枝が見えている間（残り方がこれより上）。
constexpr float kBranchFadeFrom = 0.45f;
// 道を横切る長い線（追跡戦）の枝・迷い枝の長さを決める時に、雷の長さとして使う上限 (m。線が長くても枝は伸ばさない)。
constexpr float kLineBranchSpan = 28.0f;
// 道を横切る長い線の予兆：細い線の点の数、淡い帯の点の数、火花 1 本の点の数。
constexpr size_t kLinePoints = 18;
constexpr size_t kBandPoints = 5;
constexpr size_t kCracklePoints = 4;
// …落ちる直前（予兆のこの割合から先）は、またたきをやめて強く光る（もう動かない。ここへ落ちる）。
constexpr float kLineLockFrom = 0.84f;
// …帯電した帯の脈の速さ (rad/秒)、火花が弾け直す速さ（回/秒）、火花を集める幅（プレイヤーのいるあたりから前後 m）。
constexpr float kSheathPulse = 16.0f;
constexpr float kCrackleRate = 22.0f;
constexpr float kCrackleSpanMeters = 16.0f;
// 落ちた瞬間に線ぜんたいが光る帯：残る光の間の明るさ（落ちた瞬間に対する割合）。
constexpr float kFlashLinger = 0.22f;
// 雷 1 本が使う点の目安（枠の残りがこれより少なければ、枝を減らす）。
constexpr size_t kPointsPerBranch = kBranchPoints + kTwigPoints;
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
// 最初の波（道筋）は seed で決まり、残りの波は reshape で決まる（走り直すたびに reshape を変えると、道筋はそのままで
// 細かい形だけが変わる）。
template <size_t N>
void Jagged(Vec3 from, Vec3 to, float jag, uint32_t seed, uint32_t reshape, std::array<Vec3, N>& points) {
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
            const uint32_t base = wave == 0 ? seed : Mix(seed, reshape + 977u);
            const uint32_t a = Mix(base, static_cast<uint32_t>(wave) * 131u + static_cast<uint32_t>(knot));
            const uint32_t b = Mix(base, static_cast<uint32_t>(wave) * 131u + static_cast<uint32_t>(knot) + 1u);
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

// 形を作り直す番号（秒が進むと変わる）。
uint32_t Reshape(float seconds, float rate) { return static_cast<uint32_t>(std::max(seconds, 0.0f) * rate); }

// 雷の折れ曲がりの大きさ（長さに対する割合）。道を横切る長い線は、長さに寄らず決まった大きさ (m) にする（どの列・
// 段の雷かが読めるように）。
float JagOf(const SerpentBolt& bolt, const SerpentLook& look) {
    if (!bolt.line)
        return look.boltJag;
    return look.boltLineJagMeters / std::max(Length(Difference(bolt.target, bolt.origin)), 1.0f);
}

// 芯の無い淡い帯を、from から to へまっすぐ足す（幅を負にして渡すと、シェーダーが淡い帯として描く）。
void AppendBand(SerpentBodyFrame& out, Vec3 from, Vec3 to, float halfWidth, Vec3 light) {
    std::array<Vec3, kBandPoints> points{};
    for (size_t index = 0; index < kBandPoints; ++index)
        points[index] = Lerp(from, to, static_cast<float>(index) / static_cast<float>(kBandPoints - 1));
    Append(out, points.data(), points.size(), -halfWidth, -halfWidth, light, 1.0f);
}

// 道を横切る長い線の予兆。3 つを重ねる：
// ・帯電した帯：当たる幅の淡い光の帯が、始めから全長に見えていて、脈を打ちながら濃くなる（どこが危ないかが分かる）。
// ・先駆け：細い放電が、端から端へ段々に伸びる。伸び切った時に落ちる。
// ・火花：プレイヤーのいるあたりで、線から短い放電が弾けては消える。落ちる時が近いほど多い。
// 落ちる直前は、またたきをやめて全体が強く光る（線はもう動かない）。
void AddLineCharge(const SerpentBolt& bolt, const SerpentLook& look, Vec3 color, SerpentBodyFrame& out) {
    const float progress = Clamp01(bolt.phaseSeconds / std::max(bolt.phaseLength, 0.01f));
    const float lock = Smoothstep((progress - kLineLockFrom) / (1.0f - kLineLockFrom));
    const float flicker = Lerp(Flicker(bolt.serial, bolt.phaseSeconds, kLeaderFlicker, 0.5f), 1.0f, lock);

    const float pulse = 0.72f + 0.28f * std::sin(bolt.phaseSeconds * kSheathPulse + static_cast<float>(bolt.serial));
    const float sheath = Lerp(0.2f, 1.0f, progress * progress) * Lerp(pulse, 1.7f, lock);
    AppendBand(out, bolt.origin, bolt.target, look.boltLineSheathWidth,
               Scale(color, look.boltLineSheathIntensity * sheath));

    const uint32_t reshape = Reshape(bolt.phaseSeconds, kLeaderReshape);
    std::array<Vec3, kLinePoints> path{};
    Jagged(bolt.origin, bolt.target, JagOf(bolt, look), bolt.serial, reshape, path);
    const float level = Lerp(look.boltLineLeaderStart, 1.0f, progress * progress);
    Append(out, path.data(), path.size(), look.boltLineLeaderWidth * 0.6f, look.boltLineLeaderWidth * 0.6f,
           Scale(color, look.boltLineLeaderIntensity * 0.5f * level * flicker), 1.0f);
    const float grown = std::min(std::floor(progress * kLeaderSteps + 1.0f) / kLeaderSteps, 1.0f);
    const float reach = grown * static_cast<float>(kLinePoints - 1);
    const size_t whole = std::min(static_cast<size_t>(reach), kLinePoints - 2);
    std::array<Vec3, kLinePoints> leader = path;
    leader[whole + 1] = Lerp(leader[whole], leader[whole + 1], Clamp01(reach - static_cast<float>(whole)));
    Append(out, leader.data(), whole + 2, look.boltLineLeaderWidth, look.boltLineLeaderWidth * 1.8f,
           Scale(color, look.boltLineLeaderIntensity * Lerp(0.7f, 1.5f, lock) * flicker), 2.2f);

    const Vec3 axis = Normalize(Difference(bolt.target, bolt.origin), Vec3{0.0f, -1.0f, 0.0f});
    const float span = std::max(Length(Difference(bolt.target, bolt.origin)), 1.0f);
    const int wanted = std::clamp(look.boltLineCrackles, 0, 12);
    const int crackles = static_cast<int>(std::lround(Lerp(0.25f, 1.0f, progress) * static_cast<float>(wanted)));
    const uint32_t beat = static_cast<uint32_t>(bolt.phaseSeconds * kCrackleRate);
    for (int arc = 0; arc < crackles; ++arc) {
        const uint32_t seed = Mix(Mix(bolt.serial, beat), static_cast<uint32_t>(arc) + 501u);
        // 出たり消えたりする。
        if (Unit(Mix(seed, 1u)) > 0.72f)
            continue;
        const float along = Clamp01(bolt.mark + Signed(Mix(seed, 2u)) * kCrackleSpanMeters / span);
        const Vec3 from = Lerp(bolt.origin, bolt.target, along);
        const Vec3 random = RandomDirection(Mix(seed, 3u));
        const Vec3 side = Normalize(Difference(random, Scale(axis, Dot(random, axis))), Vec3{1.0f, 0.0f, 0.0f});
        const float length = look.boltLineCrackleReach * Lerp(0.45f, 1.0f, Unit(Mix(seed, 4u)));
        const Vec3 end = Add(from, Add(Scale(side, length), Scale(axis, length * 0.7f * Signed(Mix(seed, 5u)))));
        std::array<Vec3, kCracklePoints> spark{};
        Jagged(from, end, 0.28f, seed, 0u, spark);
        Append(out, spark.data(), spark.size(), look.boltLineLeaderWidth * 0.9f, look.boltLineLeaderWidth * 0.3f,
               Scale(color, look.boltLineLeaderIntensity * Lerp(0.5f, 1.3f, progress)), 0.25f);
    }
}

// 予兆：体から落ちる所へ、細い放電が段々に伸びる（走り直すたびに細かい形が変わる）。体のまわりには、届かない迷い枝が
// 出ては消える。落ちる所には火花が集まって強くなる。
void AddCharge(const SerpentBolt& bolt, const SerpentLook& look, Vec3 color, SerpentBodyFrame& out) {
    if (bolt.line) {
        AddLineCharge(bolt, look, color, out);
        return;
    }
    const float progress = Clamp01(bolt.phaseSeconds / std::max(bolt.phaseLength, 0.01f));
    const uint32_t reshape = Reshape(bolt.phaseSeconds, kLeaderReshape);
    std::array<Vec3, kMainPoints> path{};
    Jagged(bolt.origin, bolt.target, look.boltJag, bolt.serial, reshape, path);
    // 伸びた所まで（段々に）。先端の点は区間の途中に置く。
    const float grown = std::min(std::floor(std::pow(progress, 0.8f) * kLeaderSteps + 1.0f) / kLeaderSteps, 1.0f);
    const float reach = grown * static_cast<float>(kMainPoints - 1);
    const size_t whole = std::min(static_cast<size_t>(reach), kMainPoints - 2);
    path[whole + 1] = Lerp(path[whole], path[whole + 1], Clamp01(reach - static_cast<float>(whole)));
    const float flicker = Flicker(bolt.serial, bolt.phaseSeconds, kLeaderFlicker, 0.45f);
    const Vec3 light = Scale(color, look.boltLeaderIntensity * flicker);
    // 先端ほど明るい。
    Append(out, path.data(), whole + 2, look.boltLeaderWidth, look.boltLeaderWidth * 1.6f, Scale(light, 0.45f), 3.2f);

    // 迷い枝：体から落ちる所の方へ出て、途中で消える。出たり消えたりする。
    const Vec3 axis = Normalize(Difference(bolt.target, bolt.origin), Vec3{0.0f, -1.0f, 0.0f});
    const float length = Length(Difference(bolt.target, bolt.origin));
    for (uint32_t stray = 0u; stray < kStrayArcs; ++stray) {
        const uint32_t seed = Mix(Mix(bolt.serial, reshape / 2u), stray + 211u);
        if (Unit(Mix(seed, 1u)) > 0.35f + 0.4f * progress)
            continue;
        const Vec3 away = Normalize(Add(Scale(axis, 0.8f), RandomDirection(Mix(seed, 2u))), axis);
        const Vec3 end = Add(bolt.origin, Scale(away, length * Lerp(0.1f, 0.3f, Unit(Mix(seed, 3u)))));
        std::array<Vec3, kBranchPoints> points{};
        Jagged(bolt.origin, end, 0.2f, seed, reshape, points);
        Append(out, points.data(), points.size(), look.boltLeaderWidth, look.boltLeaderWidth * 0.4f, Scale(light, 0.5f), 0.2f);
    }

    // 落ちる所の火花：まわりから中心へ集まる短い放電。時間で形を変え、進むほど強く、小さくまとまる。
    const uint32_t tick = static_cast<uint32_t>(bolt.phaseSeconds * 20.0f);
    const float gather = std::max(bolt.radius, 0.5f) * Lerp(1.3f, 0.55f, progress);
    const Vec3 sparkLight = Scale(color, look.boltLeaderIntensity * (0.3f + 1.4f * progress * progress));
    for (uint32_t arc = 0u; arc < kSparkArcs; ++arc) {
        const uint32_t seed = Mix(Mix(bolt.serial, tick), arc + 11u);
        const Vec3 from = Add(bolt.target, Scale(RandomDirection(seed), gather * Lerp(0.6f, 1.0f, Unit(Mix(seed, 9u)))));
        std::array<Vec3, kSparkPoints> spark{};
        Jagged(from, bolt.target, 0.22f, seed, 0u, spark);
        Append(out, spark.data(), spark.size(), look.boltLeaderWidth * 0.7f, look.boltLeaderWidth, sparkLight, 1.4f);
    }
}

// 落ちた瞬間と残る光。本線は同じ道を走り直すたびに細かい形が変わり、少しずれた影の線が重なる。枝は 1 本ずつ別々に
// またたき、先に小枝が出る。落ちた所では放電が弾け、出る所（体の上）では放電が這う（道を横切る長い線は、両端が
// 遠いので出さない）。残る光の間に、雷ごとに 2〜4 度打ち直す。strength は残り方（1 が落ちた瞬間）。gain は幅と明るさの倍率。
void AddStrike(const SerpentBolt& bolt, const SerpentLook& look, Vec3 color, float strength, bool striking, float gain,
               float thin, SerpentBodyFrame& out) {
    const uint32_t reshape = Reshape(bolt.phaseSeconds, striking ? kStrikeReshape : kFadeReshape) + (striking ? 0u : 64u);
    const float jag = JagOf(bolt, look);
    std::array<Vec3, kMainPoints> path{};
    Jagged(bolt.origin, bolt.target, jag, bolt.serial, reshape, path);
    const float flicker = striking ? Flicker(bolt.serial, bolt.phaseSeconds, kStrikeFlicker, 0.8f)
                                   : Flicker(bolt.serial, bolt.phaseSeconds, kFadeFlicker, 0.35f);
    // 明るさの山：落ちた瞬間の最初の一打ちと、残る光の間の打ち直し。
    float pulse = strength * strength;
    float swell = 0.0f;
    if (striking) {
        swell = 1.0f - Clamp01(bolt.phaseSeconds / kFirstFlashSeconds);
        pulse *= 1.0f + (kFirstFlashGain - 1.0f) * swell;
    } else {
        const float elapsed = 1.0f - strength;
        // 回数と打つ所は雷ごとに決まる（同じ雷の中では動かない）。区間を回数で割り、それぞれの中で少しずらす。
        const uint32_t count = kRestrikeMin + Mix(bolt.serial, 4111u) % (kRestrikeMax - kRestrikeMin + 1u);
        const float slot = (kRestrikeTo - kRestrikeFrom) / static_cast<float>(count);
        for (uint32_t index = 0u; index < count; ++index) {
            const float at = kRestrikeFrom + slot * (static_cast<float>(index) + Lerp(0.1f, 0.7f, Unit(Mix(bolt.serial, 4127u + index))));
            const float local = (elapsed - at) / kRestrikeLength;
            if (local >= 0.0f && local < 1.0f) {
                const float order = count > 1u ? static_cast<float>(index) / static_cast<float>(count - 1u) : 0.0f;
                const float hit = Lerp(kRestrikeFirstGain, kRestrikeLastGain, order) * (1.0f - local);
                pulse = std::max(pulse, hit);
                swell = std::max(swell, hit * 0.6f);
            }
        }
    }
    const float width =
        look.boltWidth * gain * thin * (striking ? 1.0f + 0.2f * swell : 0.3f + 0.7f * std::max(strength, swell));
    const Vec3 light = Scale(color, (bolt.line ? look.boltLineIntensity : look.boltIntensity) * gain * pulse * flicker);
    // 道を横切る長い線：落ちた瞬間に、線ぜんたいが帯になって光る（残る光の間は、淡く残って消える）。
    if (bolt.line && look.boltLineFlashIntensity > 0.0f) {
        const float flash = striking ? 1.0f + swell : kFlashLinger * strength * strength + swell;
        AppendBand(out, bolt.origin, bolt.target,
                   look.boltLineFlashWidth * (striking ? 1.0f : Lerp(0.6f, 1.0f, strength)),
                   Scale(color, look.boltLineFlashIntensity * gain * flash * flicker));
    }
    Append(out, path.data(), path.size(), width, width, light, 1.0f);
    // 影の線：同じ道筋を、別の細かい形で。
    if (pulse > 0.15f) {
        std::array<Vec3, kMainPoints> ghost{};
        Jagged(bolt.origin, bolt.target, jag * 1.25f, bolt.serial, reshape * 7u + 13u, ghost);
        Append(out, ghost.data(), ghost.size(), width * kGhostWidth, width * kGhostWidth, Scale(light, kGhostLight), 1.0f);
        // 道を横切る長い線は、もう 1 本、大きくうねる細い線を重ねる（太い 1 本の棒に見えないように）。
        if (bolt.line) {
            Jagged(bolt.origin, bolt.target, jag * 2.4f, bolt.serial + 7u, reshape * 5u + 3u, ghost);
            Append(out, ghost.data(), ghost.size(), width * kGhostWidth * 0.6f, width * kGhostWidth * 0.6f,
                   Scale(light, kGhostLight * 0.6f), 1.0f);
        }
    }

    const float branchStrength =
        striking ? 1.0f : std::max(Clamp01((strength - kBranchFadeFrom) / (1.0f - kBranchFadeFrom)), swell);
    const Vec3 axis = Normalize(Difference(bolt.target, bolt.origin), Vec3{0.0f, -1.0f, 0.0f});
    const float span = Length(Difference(bolt.target, bolt.origin));
    const float length = bolt.line ? std::min(span, kLineBranchSpan) : span;
    if (branchStrength > 0.0f) {
        // 枠の残りに収まる数だけ（何本も同時に落ちる時は、枝を減らす）。
        const size_t room = kSerpentBoltPointCapacity - std::min(out.boltPointCount, kSerpentBoltPointCapacity);
        const uint32_t wanted =
            static_cast<uint32_t>(std::clamp(bolt.line ? look.boltLineBranches : look.boltBranches, 0, 10));
        const uint32_t branches = std::min(
            wanted, static_cast<uint32_t>(room > 160u ? (room - 160u) / kPointsPerBranch : 0u));
        for (uint32_t branch = 0u; branch < branches; ++branch) {
            const uint32_t seed = Mix(bolt.serial, branch + 101u);
            // 1 本ずつ別々にまたたく（消えている時は描かない）。
            const float blink = Unit(Mix(seed, reshape / 2u + 7u));
            if (!striking && blink < 0.35f)
                continue;
            // 本線の途中から、進む向きと横の間へ出る。
            const size_t start = 2u + static_cast<size_t>(Unit(Mix(seed, 1u)) * static_cast<float>(kMainPoints - 8));
            const Vec3 away = Normalize(Add(Scale(axis, 0.7f), RandomDirection(Mix(seed, 2u))), axis);
            const Vec3 end = Add(path[start], Scale(away, length * Lerp(0.1f, 0.34f, Unit(Mix(seed, 3u)))));
            std::array<Vec3, kBranchPoints> points{};
            Jagged(path[start], end, 0.2f, seed, reshape, points);
            const float level = branchStrength * Lerp(0.55f, 1.0f, blink);
            // 根元は動かさない（Jagged は両端を止める）。先へ行くほど細く暗い。
            Append(out, points.data(), points.size(), width * kBranchWidth, width * kBranchWidth * 0.3f,
                   Scale(light, kBranchLight * level), 0.3f);
            if ((seed & 1u) == 0u) {
                const Vec3 turn = Normalize(Add(away, Scale(RandomDirection(Mix(seed, 5u)), 0.9f)), away);
                const Vec3 tip = Add(points[kBranchPoints / 2], Scale(turn, length * Lerp(0.05f, 0.14f, Unit(Mix(seed, 6u)))));
                std::array<Vec3, kTwigPoints> twig{};
                Jagged(points[kBranchPoints / 2], tip, 0.22f, Mix(seed, 8u), reshape, twig);
                Append(out, twig.data(), twig.size(), width * kTwigWidth, width * kTwigWidth * 0.3f,
                       Scale(light, kTwigLight * level), 0.2f);
            }
        }
    }
    if (bolt.line || (!striking && swell <= 0.0f))
        return;
    const float burst = striking ? 1.0f : swell;
    // 落ちた所で弾ける放電（当たる半径まで届く。走り直すたびに向きが変わる）。細い雷（島の上の戦い）では、プレイヤーの
    // 足もとで見るので、短く細くする（太く長いと、地面に描いた白い折れ線に見える）。
    const float near = thin < 1.0f ? kNearBurstScale : 1.0f;
    for (uint32_t arc = 0u; arc < kBurstArcs; ++arc) {
        const uint32_t seed = Mix(Mix(bolt.serial, reshape / 2u), arc + 301u);
        const Vec3 end = Add(bolt.target, Scale(RandomDirection(seed), std::max(bolt.radius, 0.5f) * near *
                                                                         Lerp(0.6f, 1.25f, Unit(Mix(seed, 4u)))));
        std::array<Vec3, kBurstPoints> points{};
        Jagged(bolt.target, end, 0.24f, seed, reshape, points);
        Append(out, points.data(), points.size(), width * kBurstWidth * near, width * kBurstWidth * 0.25f * near,
               Scale(light, kBurstLight * burst), 0.25f);
    }
    // 出る所で這う放電（体の煙の表を走る）。
    for (uint32_t arc = 0u; arc < kRootArcs; ++arc) {
        const uint32_t seed = Mix(Mix(bolt.serial, reshape / 2u), arc + 401u);
        const Vec3 side = Normalize(Difference(RandomDirection(seed), Scale(axis, 0.6f)), axis);
        const Vec3 end = Add(bolt.origin, Scale(side, std::max(bolt.radius, 0.5f) * Lerp(1.0f, 2.2f, Unit(Mix(seed, 4u)))));
        std::array<Vec3, kBurstPoints> points{};
        Jagged(bolt.origin, end, 0.3f, seed, reshape, points);
        Append(out, points.data(), points.size(), width * kBurstWidth, width * kBurstWidth * 0.3f,
               Scale(light, kBurstLight * burst * 0.8f), 0.3f);
    }
}

} // namespace

void SerpentBoltShape::Build(const SerpentState& serpent, const SerpentLook& look, SerpentBodyFrame& out) {
    out.boltShape[0] = std::max(look.boltHalo, 1.0f);
    out.boltShape[1] = 1.2f;
    out.boltShape[2] = look.boltHaloStrength;
    out.boltShape[3] = 0.3f;
    if (!look.lookEnabled || serpent.mode == SerpentMode::Hidden)
        return;
    // 島の上の戦いの落雷は、芯を細くする（太い白い帯にしない）。
    const float thin = serpent.mode == SerpentMode::Arena ? std::max(look.arenaBoltWidthScale, 0.05f) : 1.0f;
    for (const SerpentBolt& bolt : serpent.bolts)
        Add(bolt, look, 1.0f, out, thin);
}

void SerpentBoltShape::Add(const SerpentBolt& bolt, const SerpentLook& look, float gain, SerpentBodyFrame& out,
                           float thin) {
    const Vec3 color{look.boltColor.r, look.boltColor.g, look.boltColor.b};
    switch (bolt.phase) {
    case SerpentBoltPhase::Charge: AddCharge(bolt, look, color, out); break;
    case SerpentBoltPhase::Strike: AddStrike(bolt, look, color, 1.0f, true, gain, thin, out); break;
    case SerpentBoltPhase::Fade:
        AddStrike(bolt, look, color, 1.0f - Clamp01(bolt.phaseSeconds / std::max(bolt.phaseLength, 0.01f)), false, gain,
                  thin, out);
        break;
    default: break;
    }
}

void SerpentBoltShape::AddLine(const HIKARI::GameProjectFloat3* points, size_t count, float widthFrom, float widthTo,
                               HIKARI::GameProjectFloat3 light, float lightTo, SerpentBodyFrame& out) {
    Append(out, points, count, widthFrom, widthTo, light, lightTo);
}

} // namespace Project_TD2_2
