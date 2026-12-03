#include "SerpentBodyShape.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "../Common/FieldValues.h"
#include "../Common/VectorMath.h"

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

// 背骨の折れ線（頭の先 + 背骨の点）と、点までの長さ。
struct Path {
    std::array<Vec3, kSerpentSpineCapacity + 1> points{};
    std::array<float, kSerpentSpineCapacity + 1> arcs{};
    size_t count = 0;
};

void Store(float target[3], Vec3 value) {
    target[0] = value.x;
    target[1] = value.y;
    target[2] = value.z;
}

// 折れ線の上の、先から arc (m) の点（隣の点を使ってなめらかにつなぐ）。
Vec3 SamplePath(const Path& path, float arc) {
    if (path.count == 0)
        return {};
    if (arc <= 0.0f || path.count == 1)
        return path.points[0];
    size_t index = 0;
    while (index + 2 < path.count && path.arcs[index + 1] < arc)
        ++index;
    const float span = std::max(path.arcs[index + 1] - path.arcs[index], 1.0e-4f);
    const float t = Clamp01((arc - path.arcs[index]) / span);
    const Vec3 p1 = path.points[index];
    const Vec3 p2 = path.points[index + 1];
    const Vec3 p0 = index > 0 ? path.points[index - 1] : Add(p1, Difference(p1, p2));
    const Vec3 p3 = index + 2 < path.count ? path.points[index + 2] : Add(p2, Difference(p2, p1));
    // 隣の区間の長さが大きく違うと行き過ぎるので、接線はこの区間の長さに揃える。
    const Vec3 m1 = Scale(Normalize(Difference(p2, p0), Difference(p2, p1)), span);
    const Vec3 m2 = Scale(Normalize(Difference(p3, p1), Difference(p2, p1)), span);
    const float t2 = t * t;
    const float t3 = t2 * t;
    const float h1 = 2.0f * t3 - 3.0f * t2 + 1.0f;
    const float h2 = t3 - 2.0f * t2 + t;
    const float h3 = -2.0f * t3 + 3.0f * t2;
    const float h4 = t3 - t2;
    return Add(Add(Scale(p1, h1), Scale(m1, h2)), Add(Scale(p2, h3), Scale(m2, h4)));
}

// 先から arc (m) の所の煙の半径 (m)。
float Profile(const SerpentLook& look, float radius, float total, float seconds, float arc) {
    const float headRadius = radius * look.lookHeadScale;
    const float headLength = std::max(look.lookHeadLength * radius, 0.05f);
    const float neckLength = std::max(look.lookNeckLength * radius, 0.05f);
    float value = 0.0f;
    float body = 0.0f;
    if (arc < headLength) {
        const float t = 1.0f - Clamp01(arc / headLength);
        value = headRadius * std::sqrt(std::max(1.0f - t * t, 0.0f));
    } else {
        body = Smoothstep((arc - headLength) / neckLength);
        value = Lerp(headRadius, radius, body);
    }
    value *= 1.0f + look.lookPulse * std::sin(arc * 0.22f - seconds * 1.6f) * body;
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

    const float radius = serpent.bodyRadius * look.lookRadiusScale;
    const float headRadius = radius * look.lookHeadScale;
    const float headLength = std::max(look.lookHeadLength * radius, 0.05f);
    const float tipLead = headLength * kHeadCenterAlong;
    const Vec3 forward = Normalize(serpent.headForward, Vec3{0.0f, 0.0f, 1.0f});

    // 折れ線：頭の先、頭の中心、背骨の点（近すぎる点は飛ばす）。
    Path path;
    path.points[0] = Add(serpent.headPosition, Scale(forward, tipLead));
    path.arcs[0] = 0.0f;
    path.count = 1;
    for (size_t index = 0; index < serpent.spineCount && path.count < path.points.size(); ++index) {
        const Vec3 point = serpent.spine[index].position;
        const float step = Length(Difference(point, path.points[path.count - 1]));
        if (step < 0.05f)
            continue;
        path.points[path.count] = point;
        path.arcs[path.count] = path.arcs[path.count - 1] + step;
        ++path.count;
    }
    const float total = std::min(path.arcs[path.count - 1], serpent.bodyLength + tipLead);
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

    for (size_t index = 0; index < count; ++index) {
        SerpentBodyRing& ring = rings[index];
        Store(ring.center, SamplePath(path, ring.arc));
        ring.radius = std::max(Profile(look, radius, total, state.seconds, ring.arc), 0.02f);
        // 追跡戦の間だけ、カメラのすぐ前の煙を薄くする（シェーダーが輪のこの値を読む。0 は掛けない）。
        ring.nearFade = serpent.mode == SerpentMode::Chase ? std::max(look.lookChaseNearFade, 0.0f) : 0.0f;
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
    Vec3 up = Difference(serpent.headUp, Scale(forward, Dot(serpent.headUp, forward)));
    if (Length(up) < 0.2f)
        up = Difference(state.eyeUp, Scale(forward, Dot(state.eyeUp, forward)));
    if (Length(up) < 1.0e-3f)
        up = Cross(forward, Vec3{1.0f, 0.0f, 0.0f});
    up = Normalize(up, Vec3{0.0f, 1.0f, 0.0f});
    state.eyeUp = up;
    const Vec3 right = Cross(up, forward);
    const Vec3 eyeBase = Add(serpent.headPosition, Add(Scale(forward, look.lookEyeForward * headRadius),
                                                       Scale(up, look.lookEyeHeight * headRadius)));
    // 目は細長く、外側がつり上がって後ろへ流れる。窪みは、目から外・前へ開く（長い方の向きに直角）。
    SerpentTubeValues& values = tube.values;
    const auto placeEye = [&](float side, float position[3], float facing[3], float axis[3]) {
        Store(position, Add(eyeBase, Scale(right, side * look.lookEyeSide * headRadius)));
        const Vec3 longAxis = Normalize(
            Add(Add(Scale(right, side * 0.8f), Scale(up, look.lookEyeSlant)), Scale(forward, -0.45f)), right);
        const Vec3 outward = Add(Add(Scale(right, side * 0.75f), Scale(forward, 0.6f)), Scale(up, 0.2f));
        Store(axis, longAxis);
        Store(facing, Normalize(Difference(outward, Scale(longAxis, Dot(outward, longAxis))), forward));
    };
    placeEye(1.0f, values.eyeA, values.eyeFacingA, values.eyeAxisA);
    placeEye(-1.0f, values.eyeB, values.eyeFacingB, values.eyeAxisB);
    values.eyeStretch = std::max(look.lookEyeStretch, 1.0f);
    values.eyeWiden = look.lookEyeSocket;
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
    constants.albedoDensity[3] = look.lookDensity;
    constants.timeNoise[0] = state.seconds;
    constants.timeNoise[1] = 1.0f / std::max(look.lookBillowSize * radius, 0.05f);
    constants.timeNoise[2] = 1.0f / std::max(look.lookDetailSize * radius, 0.05f);
    constants.timeNoise[3] = look.lookFlowSpeed;
    constants.shape[0] = look.lookErosion;
    constants.shape[1] = look.lookEdgeHardness;
    constants.shape[2] = look.lookTwist;
    constants.shape[3] = look.lookSpin;
    const float glow = look.lookGlowIntensity * Lerp(0.6f, 1.0f, charge);
    constants.glow[0] = look.lookGlowColor.r * glow;
    constants.glow[1] = look.lookGlowColor.g * glow;
    constants.glow[2] = look.lookGlowColor.b * glow;
    constants.glow[3] = Clamp01(look.lookFogAmount);
    const float eye = look.lookEyeIntensity * (1.0f + look.lookEyeRoar * roar);
    constants.eye[0] = look.lookEyeColor.r * eye;
    constants.eye[1] = look.lookEyeColor.g * eye;
    constants.eye[2] = look.lookEyeColor.b * eye;
    constants.eye[3] = look.lookEyeIntensity > 0.0f ? std::max(look.lookEyeSize * headRadius, 0.01f) : 0.0f;
    constants.fade[0] = look.lookSeaHeight;
    constants.fade[1] = 1.0f / std::max(look.lookSeaFade, 0.1f);
    constants.fade[2] = Clamp01(serpent.presence);
    constants.light[0] = look.lookSunScale;
    constants.light[1] = look.lookSkyScale;
    constants.light[2] = look.lookShadow;
    // 殻は、輪郭の崩れで煙が届く所までを包む。
    constants.light[3] = 1.0f + look.lookErosion * 0.5f + 0.06f;
    // 数える刻み：体の太さ（殻の直径）を横切る間に lookSteps 回（遠くから見た時。近くでは描画の側で細かくする）。
    constants.fade[3] = 2.0f * radius * constants.light[3] / static_cast<float>(std::max(look.lookSteps, 4));
    constants.extra[0] = look.lookDetailAmount;
    constants.extra[1] = 1.0f / std::max(look.lookGlowSpacing, 1.0f);
    constants.extra[2] = look.lookGlowSpeed;
    constants.extra[3] = look.lookLocalLight;
}

} // namespace Project_TD2_2
