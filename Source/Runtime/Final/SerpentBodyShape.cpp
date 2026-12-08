#include "SerpentBodyShape.h"

#include <algorithm>
#include <cmath>

#include "../Common/FieldValues.h"
#include "../Common/VectorMath.h"
#include "SerpentBodyModels.h"
#include "SerpentFluid.h"
#include "SerpentSpinePath.h"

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

// 頭の中心が、頭の先の丸みの長さのどこにあるか（先からの割合）。
constexpr float kHeadCenterAlong = 0.62f;
// 輪の間隔（体の半径に対する倍率）：頭のまわりは細かく、体は粗く。
constexpr float kFineSpacing = 0.14f;
constexpr float kCoarseSpacing = 0.5f;
// 吠えた時に目と体の中の光が強まる長さ（秒）：立ち上がりと、その後の消え方。
constexpr float kRoarRise = 0.12f;
constexpr float kRoarFall = 1.6f;
// にらんだ時の目の光が灯る秒と、戻る秒。
constexpr float kGlareRise = 0.25f;
constexpr float kGlareFall = 0.8f;

using VectorMath::Store;

// 流体が覆っている所の先で、煙の管を元の太さへ戻す長さ (m)。
constexpr float kCoverBlendMeters = 12.0f;
// 流体が煙を入れられない首だけを煙の管で見せる時、覆っている所との境をぼかす長さ (m)。
constexpr float kTubeBlendMeters = 6.0f;

// 中の実体の頭を包む煙：鼻先の丸みの長さと太さ（頭を包む煙の太さに対する割合）。鼻先から頭の中心へ太くなる。
constexpr float kWrapNoseLength = 0.3f;
constexpr float kWrapNoseRadius = 0.6f;
// …先を、頭の中心の線から下へずらす長さ（煙の頭の基準の大きさに対する倍率。あごの下も煙に入れる）。
constexpr float kWrapTipDrop = 0.3f;
// 目の光だけの管：目の長い方の半分の長さに足す余白（目の短い方の半径に対する倍率。光のにじみが収まる幅）。
constexpr float kEyeTubePad = 3.0f;
// 体のモデルの出っ張りが届く所（SerpentBodyModels::BodyReach）の上に、必ず残す煙の厚さ（煙の管の半径に対する割合）。
// 煙の谷を、これより内へ削らない（谷の底から実体の面が出ない）。
constexpr float kCoreCover = 0.15f;

// 頭の煙の形。
struct HeadShape {
    // 先から、頭の煙が体へ細くなり始める所までの長さ (m)。
    float length = 0.0f;
    // 一番太い所の半径 (m)。
    float radius = 0.0f;
    // 先から、頭の中心までの長さ (m)。0 以下なら、先の丸みだけの頭（中の実体が無い時）。
    float lead = 0.0f;
};

// 先から arc (m) の所の、頭の煙の半径 (m)。arc は head.length より手前。
float HeadProfile(const HeadShape& head, float arc) {
    if (head.lead <= 0.0f) {
        const float t = 1.0f - Clamp01(arc / head.length);
        return head.radius * std::sqrt(std::max(1.0f - t * t, 0.0f));
    }
    // 鼻先は細い丸み、そこから頭の中心へ太くなり、頭の後ろの端まで太いまま。
    const float noseLength = head.lead * kWrapNoseLength;
    const float nose = head.radius * kWrapNoseRadius;
    if (arc < noseLength) {
        const float t = 1.0f - Clamp01(arc / noseLength);
        return nose * std::sqrt(std::max(1.0f - t * t, 0.0f));
    }
    return Lerp(nose, head.radius, Smoothstep((arc - noseLength) / std::max(head.lead - noseLength, 0.05f)));
}

// 先から arc (m) の所の煙の半径 (m)。
// core は、流体の煙が体を覆っている間の体の細さ（頭は変えない。1 で元のまま）。cover は、先から、流体が覆っている所
// までの長さ（その先は元の太さへ戻す）。
float Profile(const SerpentLook& look, float radius, const HeadShape& head, float core, float cover, float total,
              float seconds, float arc) {
    const float headLength = head.length;
    const float headRadius = head.radius;
    const float neckLength = std::max(look.lookNeckLength * radius, 0.05f);
    float value = 0.0f;
    float body = 0.0f;
    float thin = 1.0f;
    if (arc < headLength) {
        value = HeadProfile(head, arc);
    } else {
        body = Smoothstep((arc - headLength) / neckLength);
        thin = Lerp(core, 1.0f, Smoothstep((arc - cover) / kCoverBlendMeters));
        value = Lerp(headRadius, radius * thin, body);
    }
    // 流体が覆って細くした所は、脈打たせない（細い管が数珠のように見えるため）。
    const float covered = 1.0f - core;
    const float pulse = body * (covered > 0.01f ? Clamp01((thin - core) / covered) : 1.0f);
    value *= 1.0f + look.lookPulse * std::sin(arc * 0.22f - seconds * 1.6f) * pulse;
    const float tailLength = std::max(std::min(look.lookTailLength, total * 0.6f), 0.05f);
    value *= std::pow(Clamp01((total - arc) / tailLength), 0.65f);
    return value;
}

} // namespace

void SerpentBodyShape::Advance(SerpentLook& look, float dt) { look.state.seconds += std::max(dt, 0.0f); }

void SerpentBodyShape::Build(const SerpentState& serpent, SerpentLook& look, SerpentBodyFrame& out) {
    SerpentLookState& state = look.state;
    if (!look.lookEnabled || serpent.mode == SerpentMode::Hidden || serpent.presence <= 0.0f ||
        serpent.spineCount < 2 || serpent.bodyRadius <= 0.0f || out.tubeCount >= kSerpentTubeCapacity ||
        out.ringCount + kSerpentRingCapacity > kSerpentRingPool)
        return;
    SerpentBodyRing* rings = out.rings.data() + out.ringCount;

    // 演出の間の太さと、流体の煙が覆っている間の体の細さは、流体の側（SerpentFluid）が決める。
    const float radius = serpent.bodyRadius * look.lookRadiusScale * state.fluid.radiusScale;
    // 頭の向きは見る向き（島の上の戦いでは、進む向きと違う所を見る）。
    const Vec3 forward = Normalize(FaceForward(serpent), Vec3{0.0f, 0.0f, 1.0f});
    // 中の実体（頭・体・尾のモデル）がある時は、煙の管が、鼻先から尾まで実体をすっぽり包む（煙が竜の肌になる）。
    const bool solid = look.coreEnabled;
    if (solid && look.coreShellScale <= 0.0f)
        return;
    const float skull = SerpentBodyModels::HeadScale(look, radius);
    const float shell = look.coreBodyScale * look.coreShellScale;
    const float core = solid ? shell : state.fluid.core;
    HeadShape head;
    if (solid) {
        head.lead = std::max(skull * look.coreHeadSmokeForward, 0.05f);
        head.radius = skull * look.coreHeadSmoke;
        head.length = head.lead + SerpentBodyModels::HeadBack(look, radius);
    } else {
        head.length = std::max(look.lookHeadLength * radius, 0.05f);
        head.radius = radius * look.lookHeadScale;
    }
    const float headLength = head.length;
    const float headRadius = head.radius;
    // 先から、頭の中心までの長さ。
    const float tipLead = solid ? head.lead : headLength * kHeadCenterAlong;

    // 折れ線：頭の先、背骨の点（近すぎる点は飛ばす）。
    Vec3 tip = Add(serpent.headPosition, Scale(forward, tipLead));
    if (solid)
        tip = Add(tip, Scale(SerpentBodyModels::HeadUp(serpent, look), -kWrapTipDrop * skull));
    const SerpentSpinePath path = SerpentSpinePath::Build(serpent, tip);
    const float total = std::min(path.total, serpent.bodyLength + tipLead);
    if (path.count < 2 || total < 0.5f)
        return;

    // 輪を置く長さ：頭と首は細かく、その先は粗く。枠に収まらなければ粗い方を広げる。
    const float fine = std::max(radius * kFineSpacing, 0.05f);
    const float headZone = headLength + look.lookNeckLength * radius;
    float coarse = std::max(radius * kCoarseSpacing, fine);
    const float fineCount = std::min(total, headZone) / fine + 8.0f;
    const float room = static_cast<float>(kSerpentRingCapacity) - fineCount - 4.0f;
    if (total > headZone && room > 1.0f)
        coarse = std::max(coarse, (total - headZone) / room);
    size_t count = 0;
    float arc = 0.0f;
    while (count + 1 < kSerpentRingCapacity && arc < total) {
        rings[count].arc = arc;
        ++count;
        const float blend = Smoothstep((arc - headZone * 0.7f) / std::max(headZone * 0.6f, 0.1f));
        arc += Lerp(fine, coarse, blend);
    }
    rings[count].arc = total;
    ++count;

    const bool smokeBody = SerpentFluid::SmokeBody(look);
    for (size_t index = 0; index < count; ++index) {
        SerpentBodyRing& ring = rings[index];
        Store(ring.center, path.Smooth(ring.arc));
        // 中の実体がある時は、頭から尾まで殻の太さのまま（流体が覆っているかどうかで変えない）。
        // 体をすべて流体の煙で作る時：流体が覆っている間（fluid.core が 0 へ寄っている間）は、流体が煙を入れられない首
        // （coverFrom より手前）だけに太さを残す。覆えていない間（fluid.core が 1）は、体じゅうを煙の管で見せる。
        const float front = Smoothstep((state.fluid.coverFrom + tipLead - ring.arc) / kTubeBlendMeters);
        const float show =
            smokeBody && serpent.mode == SerpentMode::Arena ? Lerp(front, 1.0f, Clamp01(state.fluid.core)) : 1.0f;
        ring.radius =
            std::max(Profile(look, radius, head, core, solid ? total + 1000.0f : state.fluid.coverArc + tipLead, total,
                             state.seconds, ring.arc) * show,
                     0.02f);
        // 追跡戦と、その続きの締めの演出（吸い込みの前）の間だけ、カメラのすぐ前の煙を薄くする（シェーダーが輪のこの値を
        // 読む。0 は掛けない）。
        const bool chasing = serpent.mode == SerpentMode::Chase || serpent.mode == SerpentMode::Staged;
        ring.nearFade = chasing ? std::max(look.lookChaseNearFade, 0.0f) : 0.0f;
    }

    // 向き：尾へ向かう接線と、模様の基準の向き（頭から最小の回転で運ぶ）。
    Vec3 normal = state.frameNormal;
    Vec3 previousTangent = Scale(forward, -1.0f);
    for (size_t index = 0; index < count; ++index) {
        const size_t back = index > 0 ? index - 1 : index;
        const size_t next = index + 1 < count ? index + 1 : index;
        const Vec3 from{rings[back].center[0], rings[back].center[1], rings[back].center[2]};
        const Vec3 to{rings[next].center[0], rings[next].center[1], rings[next].center[2]};
        const Vec3 tangent = Normalize(Difference(to, from), previousTangent);
        normal = Difference(normal, Scale(tangent, Dot(normal, tangent)));
        if (Length(normal) < 1.0e-3f) {
            // 基準が接線と重なった時は、接線に直角な向きを選び直す。
            normal = Cross(tangent, std::fabs(tangent.y) < 0.9f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f});
        }
        normal = Normalize(normal, Vec3{0.0f, 1.0f, 0.0f});
        if (index == 0)
            state.frameNormal = normal;
        Store(rings[index].tangent, tangent);
        Store(rings[index].normal, normal);
        previousTangent = tangent;
    }
    SerpentTube& tube = out.tubes[out.tubeCount++];
    tube = {};
    tube.firstRing = out.ringCount;
    tube.ringCount = count;
    out.ringCount += count;

    // 目：頭の中心から前・左右・上。頭が真上や真下を向いている時は、前のフレームの上の向きを使う。
    const Vec3 faceUp = FaceUp(serpent);
    Vec3 up = Difference(faceUp, Scale(forward, Dot(faceUp, forward)));
    if (Length(up) < 0.2f)
        up = Difference(state.eyeUp, Scale(forward, Dot(state.eyeUp, forward)));
    if (Length(up) < 1.0e-3f)
        up = Cross(forward, Vec3{1.0f, 0.0f, 0.0f});
    up = Normalize(up, Vec3{0.0f, 1.0f, 0.0f});
    state.eyeUp = up;
    const Vec3 right = Cross(up, forward);
    // 中の実体がある時は、頭のモデルの目の位置に合わせる（体をすべて煙で見せる時は、頭の煙の中で熱い煙が光る所。
    // 皮のあるモデルで出す時は、モデルの目）。
    const SerpentBodyModels::EyePlace modelEye = SerpentBodyModels::Eye(look, radius);
    const float eyeForward = solid ? modelEye.forward : look.lookEyeForward * headRadius;
    const float eyeHeight = solid ? modelEye.up : look.lookEyeHeight * headRadius;
    const float eyeSide = solid ? modelEye.side : look.lookEyeSide * headRadius;
    const Vec3 eyeBase = Add(serpent.headPosition, Add(Scale(forward, eyeForward), Scale(up, eyeHeight)));
    // 目は細長く、外側がつり上がって後ろへ流れる。窪みは、目から外・前へ開く（長い方の向きに直角）。
    SerpentTubeValues& values = tube.values;
    const auto placeEye = [&](float side, float position[3], float facing[3], float axis[3]) {
        Store(position, Add(eyeBase, Scale(right, side * eyeSide)));
        if (solid && modelEye.shaped) {
            // 煙の頭：頭の形の面の上の目（向きは SerpentBodyModels が決める。横・上・前 の成分）。
            const auto world = [&](Vec3 local) {
                return Add(Add(Scale(right, side * local.x), Scale(up, local.y)), Scale(forward, local.z));
            };
            Store(axis, world(modelEye.axis));
            Store(facing, world(modelEye.facing));
            return;
        }
        const Vec3 longAxis = Normalize(
            Add(Add(Scale(right, side * 0.8f), Scale(up, look.lookEyeSlant)), Scale(forward, -0.45f)), right);
        const Vec3 outward = Add(Add(Scale(right, side * 0.75f), Scale(forward, 0.6f)), Scale(up, 0.2f));
        Store(axis, longAxis);
        Store(facing, Normalize(Difference(outward, Scale(longAxis, Dot(outward, longAxis))), forward));
    };
    placeEye(1.0f, values.eyeA, values.eyeFacingA, values.eyeAxisA);
    placeEye(-1.0f, values.eyeB, values.eyeFacingB, values.eyeAxisB);
    values.eyeStretch = std::max(look.lookEyeStretch, 1.0f);
    // 目の光の短い方の半径 (m)。中の実体がある時は、目の光を消していても、頭のモデルのまわりの煙を消すのに使う。
    const float eyeRadius =
        solid || look.lookEyeIntensity > 0.0f ? std::max(look.lookEyeSize * headRadius, 0.01f) : 0.0f;
    // 中の実体がある時は、窪みを空ける代わりに、頭のモデルが出ている所（目から後ろへ coreHeadClear まで）の煙の管を
    // 消す（負の値で渡す。SerpentBody.hlsl）。
    values.eyeWiden = solid ? -std::max(look.coreHeadClear, 0.0f) * radius / eyeRadius : look.lookEyeSocket;
    values.formShade = Clamp01(look.lookFormShade);
    values.fineShade = Clamp01(look.lookFineShade);

    // 吠えた時：すぐ立ち上がって、ゆっくり消える。
    float roar = 0.0f;
    if (serpent.roarSeconds >= 0.0f && serpent.roarSeconds < kRoarRise + kRoarFall) {
        roar = serpent.roarSeconds < kRoarRise ? serpent.roarSeconds / kRoarRise
                                               : 1.0f - (serpent.roarSeconds - kRoarRise) / kRoarFall;
        roar *= roar;
    }
    const float charge = Clamp01(std::max(serpent.charge, roar));
    values.flashChance = Clamp01(Lerp(look.lookFlashIdle, look.lookFlashCharged, charge));
    values.flashRate = look.lookFlashRate;

    // シェーダーの値。
    SerpentBodyConstants& constants = tube.constants;
    constants.albedoDensity[0] = look.lookSmokeColor.r;
    constants.albedoDensity[1] = look.lookSmokeColor.g;
    constants.albedoDensity[2] = look.lookSmokeColor.b;
    // 体をすべて流体の煙で作る時：流体が覆っている間は、煙の管の煙を消す（目の光だけを描く）。覆えない間（速すぎて
    // 流体の域を出せない時）と、域の端から出た首がある間（fluid.tube。その首だけに太さがある）だけ、煙の管を出す。その間も、頭の所には出ない（上の eyeWiden：鼻先から、目の後ろ
    // coreHeadClear までは、シェーダーが煙を置かない。頭は、いつも頭の煙の域が受け持つ）。
    constants.albedoDensity[3] =
        look.lookDensity *
        (SerpentFluid::SmokeBody(look) ? Clamp01(std::max(state.fluid.core, state.fluid.tube)) : 1.0f);
    constants.timeNoise[0] = state.seconds;
    constants.timeNoise[1] = 1.0f / std::max(look.lookBillowSize * radius, 0.05f);
    constants.timeNoise[2] = 1.0f / std::max(look.lookDetailSize * radius, 0.05f);
    constants.timeNoise[3] = look.lookFlowSpeed;
    // 中の実体がある時は、煙の谷を、実体の面より内へ削らない。
    const float erosion =
        solid ? std::min(
                    std::max(look.coreShellErosion, 0.0f),
                    std::max(2.0f * (1.0f - SerpentBodyModels::BodyReach(look) / std::max(look.coreShellScale, 1.0f) -
                                     kCoreCover),
                             0.0f))
              : look.lookErosion;
    constants.shape[0] = erosion;
    constants.shape[1] = look.lookEdgeHardness;
    constants.shape[2] = look.lookTwist;
    constants.shape[3] = look.lookSpin;
    const float glow = look.lookGlowIntensity * Lerp(0.6f, 1.0f, charge);
    constants.glow[0] = look.lookGlowColor.r * glow;
    constants.glow[1] = look.lookGlowColor.g * glow;
    constants.glow[2] = look.lookGlowColor.b * glow;
    constants.glow[3] = Clamp01(look.lookFogAmount);
    // 中の実体がある時は、目そのもの（頭の煙の中で光る熱い煙。皮のあるモデルで出す時は、モデルの自分で光る目）の上に、
    // 煙に描く光を重ねる。
    // 島の上の戦いで弱るほど、目が暗くなる。
    const float health = serpent.mode == SerpentMode::Arena ? Clamp01(serpent.health) : 1.0f;
    // にらんだ時：すっと灯り、しばらく強いまま、ゆっくり戻る。
    float glare = 0.0f;
    if (serpent.glareSeconds >= 0.0f) {
        const float hold = std::max(look.lookEyeGlareSeconds, 0.0f);
        glare = serpent.glareSeconds < kGlareRise ? serpent.glareSeconds / kGlareRise
                : serpent.glareSeconds < kGlareRise + hold
                    ? 1.0f
                    : 1.0f - Clamp01((serpent.glareSeconds - kGlareRise - hold) / kGlareFall);
        glare = glare * glare * (3.0f - 2.0f * glare);
    }
    // 隙の間は目が強く光り、隙の間に頭へ当たると閃く。
    const float eye = look.lookEyeIntensity *
                      (1.0f + look.lookEyeRoar * roar + look.lookEyeGlare * glare +
                       look.exposedEyeGain * Clamp01(serpent.exposed) + look.hitEyeGain * look.state.fluid.hitGlow) *
                      (solid ? std::max(look.coreEyeGlint, 0.0f) : 1.0f) *
                      Lerp(Clamp01(look.lookEyeHurt), 1.0f, health);
    constants.eye[0] = look.lookEyeColor.r * eye;
    constants.eye[1] = look.lookEyeColor.g * eye;
    constants.eye[2] = look.lookEyeColor.b * eye;
    constants.eye[3] = eyeRadius;
    constants.fade[0] = look.lookSeaHeight;
    constants.fade[1] = 1.0f / std::max(look.lookSeaFade, 0.1f);
    constants.fade[2] = Clamp01(serpent.presence);
    // 中の実体を包む煙は、光の受け方を別に決める（太陽の方を向いて見ても、縁が明るく透けない黒い煙にする）。
    constants.light[0] = look.lookSunScale * (solid ? std::max(look.coreShellSun, 0.0f) : 1.0f);
    constants.light[1] = look.lookSkyScale * (solid ? std::max(look.coreShellSky, 0.0f) : 1.0f);
    constants.light[2] = look.lookShadow;
    // 殻は、輪郭の崩れで煙が届く所までを包む。
    constants.light[3] = 1.0f + erosion * 0.5f + 0.06f;
    // 数える刻み：体の太さ（殻の直径）を横切る間に lookSteps 回（遠くから見た時。近くでは描画の側で細かくする）。
    constants.fade[3] = 2.0f * radius * constants.light[3] / static_cast<float>(std::max(look.lookSteps, 4));
    constants.extra[0] = look.lookDetailAmount;
    constants.extra[1] = 1.0f / std::max(look.lookGlowSpacing, 1.0f);
    constants.extra[2] = look.lookGlowSpeed;
    constants.extra[3] = look.lookLocalLight * (solid ? std::max(look.coreShellLocal, 0.0f) : 1.0f);

    // 目の光だけの管：頭を流体の煙で作っている時、煙の頭は煙の管の頭より前まで伸び、目は煙の管の外に出る。両目の
    // まわりだけを包む短い管（節 1 つ。節をまたぐと、光の形に継ぎ目が出る）を別に足して、そこで目の光を描く（煙は
    // 置かない。体の管は、目の光を描かない）。目の光は流体の煙より先に描かれるので、前を流れる煙は本物の煙のまま目を
    // 隠す（目の所の煙は、資産 SerpentHeadSmoke の Socket の源が消して、窪みにする）。
    const bool smokeHead = solid && !look.coreSolidBody && look.coreHeadSmokeEffect.IsSet();
    if (smokeHead && eye > 0.0f && out.tubeCount < kSerpentTubeCapacity && out.ringCount + 2 <= kSerpentRingPool) {
        const float reach = eyeRadius * (values.eyeStretch + kEyeTubePad);
        const float half = eyeSide + reach;
        SerpentBodyRing* pair = out.rings.data() + out.ringCount;
        for (int k = 0; k < 2; ++k) {
            SerpentBodyRing& ring = pair[k];
            ring = {};
            Store(ring.center, Add(eyeBase, Scale(right, k == 0 ? -half : half)));
            ring.arc = k == 0 ? 0.0f : 2.0f * half;
            Store(ring.tangent, right);
            ring.radius = reach;
            Store(ring.normal, up);
        }
        SerpentTube& eyes = out.tubes[out.tubeCount++];
        eyes = {};
        eyes.firstRing = out.ringCount;
        eyes.ringCount = 2;
        out.ringCount += 2;
        eyes.values = values;
        eyes.constants = constants;
        eyes.constants.albedoDensity[3] = 0.0f;
        eyes.constants.glow[0] = 0.0f;
        eyes.constants.glow[1] = 0.0f;
        eyes.constants.glow[2] = 0.0f;
        eyes.constants.light[3] = 1.0f;
        eyes.constants.fade[3] = 2.0f * reach;
        eyes.constants.extra[3] = 0.0f;
        constants.eye[0] = 0.0f;
        constants.eye[1] = 0.0f;
        constants.eye[2] = 0.0f;
    }
}

} // namespace Project_TD2_2
