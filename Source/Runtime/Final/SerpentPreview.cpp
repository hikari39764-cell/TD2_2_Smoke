#include <algorithm>
#include <cmath>

#include "../Common/FieldValues.h"
#include "../Common/VectorMath.h"
#include "SerpentBodyShape.h"

namespace Project_TD2_2 {
namespace {

using VectorMath::Add;
using VectorMath::Difference;
using VectorMath::Normalize;
using VectorMath::Scale;
using VectorMath::Vec3;

// 背骨の点の間 (m)。
constexpr float kSpacing = 1.5f;
// 噴き上がり：始まる深さと、昇る高さ (m)。
constexpr float kRise = 150.0f;
constexpr float kStartBelow = 110.0f;
// 雷の見本：繰り返しの長さと、各段階の長さ（秒）、何本をどれだけずらすか。
constexpr float kBoltCycle = 2.6f;
constexpr float kBoltCharge = 1.0f;
constexpr float kBoltStrike = 0.12f;
constexpr float kBoltFade = 0.5f;
constexpr size_t kBoltCount = 3;
constexpr float kBoltStagger = 0.3f;
// 霧の塊の見本：繰り返しの長さ、飛ぶ長さ、消える長さ（秒）。
constexpr float kMistCycle = 4.0f;
constexpr float kMistFly = 2.6f;
constexpr float kMistEnd = 0.6f;
constexpr size_t kMistCount = 2;

// 道のりの長さ distance (m) の所の頭の位置。
Vec3 PathPoint(const SerpentLook& look, float distance) {
    const Vec3 center = ToGP(look.previewCenter);
    const float orbit = std::max(look.previewOrbit, 2.0f);
    if (look.previewMode == 2) {
        // 崖の下から真上へ噴き上がり、上で向きを変えて回り始める。
        if (distance < kRise) {
            const float sway = 2.5f * (1.0f - distance / kRise);
            return {center.x + std::sin(distance * 0.08f) * sway, center.y - kStartBelow + distance,
                    center.z + std::cos(distance * 0.06f) * sway - sway};
        }
        const float angle = (distance - kRise) / orbit;
        return {center.x + orbit * std::sin(angle), center.y + (kRise - kStartBelow) + 8.0f * std::sin(angle * 1.7f),
                center.z + orbit * (1.0f - std::cos(angle))};
    }
    const float angle = distance / orbit;
    return {center.x + orbit * std::cos(angle), center.y + 6.0f * std::sin(angle * 2.3f),
            center.z + orbit * std::sin(angle)};
}

// 雷の見本：体の上の点から、回る中心の下の方へ。予兆 → 落ちる → 残る光を繰り返す。
void StepBolts(const SerpentLook& look, SerpentState& serpent, float seconds) {
    const Vec3 center = ToGP(look.previewCenter);
    serpent.charge = 0.0f;
    for (size_t index = 0; index < kSerpentBoltCapacity; ++index) {
        SerpentBolt& bolt = serpent.bolts[index];
        bolt = {};
        const float clock = seconds - kBoltStagger * static_cast<float>(index);
        if (index >= kBoltCount || clock < 0.0f || serpent.spineCount == 0)
            continue;
        const float round = std::floor(clock / kBoltCycle);
        const float local = clock - round * kBoltCycle;
        bolt.serial = static_cast<uint32_t>(round) * static_cast<uint32_t>(kBoltCount) + static_cast<uint32_t>(index) + 1u;
        bolt.origin = serpent.spine[std::min<size_t>(8 + 10 * index, serpent.spineCount - 1)].position;
        const float angle = static_cast<float>(bolt.serial) * 2.4f;
        bolt.target = {center.x + std::cos(angle) * 12.0f, center.y - 18.0f, center.z + std::sin(angle) * 12.0f};
        bolt.radius = 4.0f;
        if (local < kBoltCharge) {
            bolt.phase = SerpentBoltPhase::Charge;
            bolt.phaseSeconds = local;
            bolt.phaseLength = kBoltCharge;
            serpent.charge = std::max(serpent.charge, local / kBoltCharge);
        } else if (local < kBoltCharge + kBoltStrike) {
            bolt.phase = SerpentBoltPhase::Strike;
            bolt.phaseSeconds = local - kBoltCharge;
            bolt.phaseLength = kBoltStrike;
            serpent.charge = 1.0f;
        } else if (local < kBoltCharge + kBoltStrike + kBoltFade) {
            bolt.phase = SerpentBoltPhase::Fade;
            bolt.phaseSeconds = local - kBoltCharge - kBoltStrike;
            bolt.phaseLength = kBoltFade;
        }
    }
}

// 霧の塊の見本：回る道の上から中心の方へ飛び、片方は薄れて消え、片方は弾ける。
void StepMists(const SerpentLook& look, SerpentState& serpent, float seconds) {
    const Vec3 center = ToGP(look.previewCenter);
    const float orbit = std::max(look.previewOrbit, 2.0f);
    for (size_t index = 0; index < kSerpentMistCapacity; ++index) {
        SerpentMist& mist = serpent.mists[index];
        mist = {};
        const float clock = seconds - kMistCycle * 0.5f * static_cast<float>(index);
        if (index >= kMistCount || clock < 0.0f)
            continue;
        const float round = std::floor(clock / kMistCycle);
        const float local = clock - round * kMistCycle;
        mist.serial = static_cast<uint32_t>(round) * static_cast<uint32_t>(kMistCount) + static_cast<uint32_t>(index) + 1u;
        const float angle = static_cast<float>(mist.serial) * 1.9f;
        const Vec3 start{center.x + std::cos(angle) * orbit, center.y + 2.0f, center.z + std::sin(angle) * orbit};
        mist.velocity = {-std::cos(angle) * 7.0f, -2.5f, -std::sin(angle) * 7.0f};
        mist.radius = 2.2f;
        const float flown = std::min(local, kMistFly);
        mist.position = Add(start, Scale(mist.velocity, flown));
        if (local < kMistFly) {
            mist.phase = SerpentMistPhase::Fly;
            mist.phaseSeconds = local;
        } else if (local < kMistFly + kMistEnd) {
            mist.phase = index == 0 ? SerpentMistPhase::Fade : SerpentMistPhase::Burst;
            mist.phaseSeconds = local - kMistFly;
        }
    }
}

} // namespace

bool SerpentPreview::Step(SerpentLook& look, float dt) {
    SerpentLookState& state = look.state;
    if (look.previewMode <= 0) {
        state.previewStarted = false;
        state.preview.mode = SerpentMode::Hidden;
        return false;
    }
    if (!state.previewStarted) {
        state.previewStarted = true;
        state.previewSeconds = 0.0f;
    }
    state.previewSeconds += std::max(dt, 0.0f);
    const float speed = std::max(look.previewSpeed, 0.01f);
    const float distance = state.previewSeconds * speed + (look.previewMode == 2 ? 0.0f : look.previewLength);
    SerpentState& serpent = state.preview;
    serpent.mode = SerpentMode::Scripted;
    serpent.speed = speed;
    serpent.bodySpeed = speed;
    serpent.bodyRadius = look.previewRadius;
    serpent.bodyLength = std::min(look.previewLength, distance);
    serpent.presence = 1.0f;
    serpent.charge = look.previewCharge;
    serpent.headPosition = PathPoint(look, distance);
    serpent.headForward =
        Normalize(Difference(PathPoint(look, distance + 0.5f), serpent.headPosition), Vec3{0.0f, 1.0f, 0.0f});
    serpent.headUp = {0.0f, 1.0f, 0.0f};
    // 体が長い時は、点の間を広げて枠に収める。
    const float spacing = std::max(kSpacing, look.previewLength / static_cast<float>(kSerpentSpineCapacity - 1));
    size_t count = 0;
    for (; count < kSerpentSpineCapacity; ++count) {
        const float back = static_cast<float>(count) * spacing;
        if (back > distance)
            break;
        serpent.spine[count].position = PathPoint(look, distance - back);
        serpent.spine[count].age = back / speed;
    }
    serpent.spineCount = count;
    if (look.previewMode == 3) {
        StepBolts(look, serpent, state.previewSeconds);
        StepMists(look, serpent, state.previewSeconds);
        // 一巡りごとに 1 度吠える（目の光り方を確かめる）。
        const float roar = std::fmod(state.previewSeconds, kBoltCycle * 2.0f);
        serpent.roarSeconds = roar;
    } else {
        serpent.roarSeconds = -1.0f;
    }
    return true;
}

} // namespace Project_TD2_2
