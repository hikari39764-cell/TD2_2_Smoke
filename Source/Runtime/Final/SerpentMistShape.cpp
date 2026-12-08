#include <algorithm>
#include <cmath>

#include "../Common/VectorMath.h"
#include "SerpentBodyShape.h"
#include "SerpentMistFluid.h"

namespace Project_TD2_2 {
namespace {

using VectorMath::Add;
using VectorMath::Clamp01;
using VectorMath::Cross;
using VectorMath::Difference;
using VectorMath::Lerp;
using VectorMath::Normalize;
using VectorMath::Scale;
using VectorMath::Vec3;

// 霧の塊 1 つの輪の数。
constexpr size_t kMistRings = 16;
// 頭の先が、塊の中心より前へ出る長さ（半径に対する倍率）。
constexpr float kMistLead = 0.9f;
// 現れる時に濃くなるまでの長さ（秒）。
constexpr float kMistAppearSeconds = 0.25f;
// ひょうたんへ引き込まれる時に細くなる割合と、弾ける時に広がる割合。
constexpr float kPulledThin = 0.6f;
constexpr float kBurstSwell = 1.8f;
// 弾ける時の尾の長さ（半径に対する倍率。丸い塊に近づく）。
constexpr float kBurstTrail = 2.2f;
// 霧の模様：大きい模様・細かい模様の大きさ（半径に対する倍率）、輪郭の崩れ、縁の硬さ。
constexpr float kMistBillow = 2.6f;
constexpr float kMistDetail = 0.9f;
constexpr float kMistErosion = 1.1f;
constexpr float kMistHardness = 3.5f;
// 煙火弾の芯が後ろへ引く尾の長さ（半径に対する倍率）。
constexpr float kBallCoreTrail = 2.2f;
// 霧の塊の太さを横切る間に数える回数。
constexpr float kMistSteps = 10.0f;

using VectorMath::Store;

} // namespace

void SerpentMistShape::Build(const SerpentState& serpent, const SerpentLook& look, SerpentBodyFrame& out) {
    if (!look.lookEnabled || serpent.mode == SerpentMode::Hidden)
        return;
    for (const SerpentMist& mist : serpent.mists) {
        if (mist.phase == SerpentMistPhase::None || mist.phase == SerpentMistPhase::Absorbed || mist.radius <= 0.0f)
            continue;
        // 細い筋は流体の煙だけで見せる。島の上の戦いの煙火弾は、玉のエフェクト（火）の中に、小さめの黒い煙の芯を置く
        // （mistBallCore。0 で芯を出さない。芯があると、火の玉が実体のある塊に見える）。
        const bool ball = serpent.mode == SerpentMode::Arena && look.mistBallEffect.IsSet();
        // 弾けた後は芯を出さない（爆発は、場の火の域の火球と煙が見せる）。
        if (mist.look == SerpentMistLook::Wisp ||
            (ball && (look.mistBallCore <= 0.0f || mist.phase == SerpentMistPhase::Burst)))
            continue;
        if (out.tubeCount >= kSerpentTubeCapacity || out.ringCount + kMistRings > kSerpentRingPool)
            break;
        // 段階ごとの現れ方・太さ・尾の長さ。
        SerpentPuff puff{};
        puff.position = mist.position;
        puff.direction = Normalize(mist.velocity, Vec3{0.0f, 0.0f, 1.0f});
        puff.presence = 1.0f;
        puff.trail = ball ? kBallCoreTrail : std::max(look.mistTrail, 1.2f);
        float swell = 1.0f;
        switch (mist.phase) {
        case SerpentMistPhase::Fly: puff.presence = Clamp01(mist.phaseSeconds / kMistAppearSeconds); break;
        case SerpentMistPhase::Pulled:
            swell = 1.0f - kPulledThin * Clamp01(mist.pull);
            puff.direction = Normalize(Difference(mist.position, mist.pullFrom), puff.direction);
            break;
        case SerpentMistPhase::Burst: {
            const float t = Clamp01(mist.phaseSeconds / std::max(look.mistBurstSeconds, 0.05f));
            swell = 1.0f + kBurstSwell * std::sqrt(t);
            puff.presence = (1.0f - t) * (1.0f - t);
            puff.trail = Lerp(puff.trail, kBurstTrail, t);
            break;
        }
        case SerpentMistPhase::Fade: {
            const float t = Clamp01(mist.phaseSeconds / std::max(look.mistFadeSeconds, 0.05f));
            swell = 1.0f + 0.4f * t;
            puff.presence = 1.0f - t;
            break;
        }
        default: break;
        }
        // 流体の煙の域の中では、流体の煙の玉が見せる（煙の管の塊は、域の外でだけ出す）。
        if (!ball)
            puff.presence *= 1.0f - SerpentMistFluid::Cover(look, mist.position);
        puff.radius = mist.radius * look.mistRadiusScale * swell * (ball ? std::min(look.mistBallCore, 1.5f) : 1.0f);
        // 煙火弾の芯は、体と同じ黒い煙で、中は光らせない（火は玉のエフェクトが見せる。追跡戦の霧の塊の紫の光は出さない）。
        puff.color = ball ? look.lookSmokeColor : look.mistColor;
        puff.density = look.mistDensity;
        puff.glowColor = look.mistGlowColor;
        puff.glowIntensity = ball ? 0.0f : look.mistGlowIntensity;
        // 中の光は、ほぼ途切れずにゆっくりまたたく（吸える霧の印）。
        puff.flashChance = ball ? 0.0f : 0.85f;
        puff.serial = mist.serial;
        AddPuff(puff, look, out);
    }
}

bool SerpentMistShape::AddPuff(const SerpentPuff& puff, const SerpentLook& look, SerpentBodyFrame& out) {
    if (puff.presence <= 0.01f || out.tubeCount >= kSerpentTubeCapacity || out.ringCount + kMistRings > kSerpentRingPool)
        return false;
    const float seconds = look.state.seconds;
    const float radius = std::max(puff.radius, 0.05f);
    const float length = radius * std::max(puff.trail, 1.2f);
    const Vec3 direction = Normalize(puff.direction, Vec3{0.0f, 0.0f, 1.0f});
    const Vec3 side =
        Normalize(Cross(direction, std::fabs(direction.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f}),
                  Vec3{1.0f, 0.0f, 0.0f});
    const Vec3 lift = Cross(side, direction);
    const float turn = static_cast<float>(puff.serial % 97u) * 1.7f;

    SerpentBodyRing* rings = out.rings.data() + out.ringCount;
    for (size_t index = 0; index < kMistRings; ++index) {
        const float arc = length * static_cast<float>(index) / static_cast<float>(kMistRings - 1);
        // 先は丸く、後ろは細く引く。
        const float head = arc < radius ? std::sqrt(std::max(1.0f - (1.0f - arc / radius) * (1.0f - arc / radius), 0.0f))
                                        : 1.0f;
        const float tail = arc > radius ? std::pow(Clamp01((length - arc) / (length - radius)), 0.75f) : 1.0f;
        // 尾は少しうねる。
        const float along = arc / length;
        const float sway = radius * 0.22f * along * along;
        const float wave = arc * 0.9f / radius - seconds * 3.0f + turn;
        Vec3 center = Add(puff.position, Scale(direction, radius * kMistLead - arc));
        center = Add(center, Add(Scale(side, std::sin(wave) * sway), Scale(lift, std::cos(wave * 0.8f) * sway)));
        SerpentBodyRing& ring = rings[index];
        Store(ring.center, center);
        ring.arc = arc;
        Store(ring.tangent, Scale(direction, -1.0f));
        ring.radius = std::max(radius * head * tail, 0.02f);
        Store(ring.normal, lift);
    }
    SerpentTube& tube = out.tubes[out.tubeCount++];
    tube = {};
    tube.firstRing = out.ringCount;
    tube.ringCount = kMistRings;
    out.ringCount += kMistRings;

    SerpentTubeValues& values = tube.values;
    values.formShade = 0.55f;
    values.fineShade = 0.4f;
    values.flashChance = puff.flashChance;
    values.flashRate = 6.0f;

    SerpentBodyConstants& constants = tube.constants;
    constants.albedoDensity[0] = puff.color.r;
    constants.albedoDensity[1] = puff.color.g;
    constants.albedoDensity[2] = puff.color.b;
    constants.albedoDensity[3] = puff.density;
    // 塊ごとに模様をずらす。
    constants.timeNoise[0] = seconds + turn * 7.0f;
    constants.timeNoise[1] = 1.0f / (kMistBillow * radius);
    constants.timeNoise[2] = 1.0f / (kMistDetail * radius);
    constants.timeNoise[3] = 2.0f;
    constants.shape[0] = kMistErosion;
    constants.shape[1] = kMistHardness;
    constants.shape[2] = 0.25f / radius;
    constants.shape[3] = 0.8f;
    constants.glow[0] = puff.glowColor.r * puff.glowIntensity;
    constants.glow[1] = puff.glowColor.g * puff.glowIntensity;
    constants.glow[2] = puff.glowColor.b * puff.glowIntensity;
    constants.glow[3] = 0.6f;
    // 雲海で切らない（高さの下限を十分に低くする）。
    constants.fade[0] = -1.0e7f;
    constants.fade[1] = 1.0f;
    constants.fade[2] = puff.presence;
    constants.light[0] = look.lookSunScale * puff.lightScale;
    constants.light[1] = look.lookSkyScale * puff.lightScale;
    constants.light[2] = 0.6f;
    constants.light[3] = 1.0f + kMistErosion * 0.5f + 0.06f;
    constants.fade[3] = 2.0f * radius * constants.light[3] / kMistSteps;
    constants.extra[0] = 0.6f;
    constants.extra[1] = 1.0f / (radius * 1.5f);
    constants.extra[2] = 0.8f;
    constants.extra[3] = look.lookLocalLight;
    return true;
}

} // namespace Project_TD2_2
