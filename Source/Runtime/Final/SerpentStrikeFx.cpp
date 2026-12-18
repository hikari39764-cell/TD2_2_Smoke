#include "SerpentStrikeFeel.h"

#include <algorithm>
#include <cmath>
#include <string_view>

#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Project/CameraViewSnapshot.h"
#include "../Common/ComponentLookup.h"
#include "../Common/VectorMath.h"
#include "../Mount/CloudMountSpeedFx.h"
#include "../Player/Player.h"
#include "../Player/PlayerRules.h"
#include "SerpentLookComponent.h"

namespace Project_TD2_2 {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;
using VectorMath::Clamp01;
using VectorMath::Dot;
using VectorMath::Normalize;
using VectorMath::Scale;
using VectorMath::Smoothstep;

// 全画面の効果の出し元と優先度（全画面の効果は、優先度のいちばん高い 1 つしか掛からない。目覚めたひょうたんの効果 7 と
// 咆哮・突きの流れ 6 の上、ボスの演出の白黒の閃き 10 の下）。かすめた時は、ひょうたんの効果の下。
constexpr uint64_t kPostSource = 0x5444325310ull;
constexpr int32_t kBlowPostPriority = 8;
constexpr int32_t kNearPostPriority = 6;
// カメラの出し元と優先度（出し元が違う物は足し合わさる）。
constexpr uint64_t kBlowPunchSource = 0x5444325312ull;
constexpr uint64_t kCannonPunchSource = 0x5444325314ull;
constexpr uint64_t kTremorSource = 0x5444325316ull;
constexpr int kCameraPriority = 320;
// 効果の資産（SerpentStrike.hposteffect）の置き場所と、毎フレーム送る成分（残りは資産の項目）。
constexpr uint32_t kFlowSlot = 0u;
constexpr uint32_t kDragSlot = 1u;
constexpr uint32_t kDarkSlot = 2u;
constexpr uint32_t kEdgeSlot = 3u;
constexpr uint32_t kBurnSlot = 4u;
constexpr uint32_t kBurnColorSlot = 5u;
constexpr uint32_t kRingSlot = 6u;
constexpr uint32_t kGuardSlot = 8u;
// プレイヤーの、守る円の中心の高さ（足もとから m）。
constexpr float kGuardHeight = 1.0f;
constexpr uint32_t kX = 1u;
constexpr uint32_t kY = 2u;
constexpr uint32_t kZ = 4u;
constexpr uint32_t kW = 8u;
// 焼けが引く秒、輪が広がり切る秒、衝撃の一枚を消す秒。
constexpr float kBurnSeconds = 0.2f;
constexpr float kRingSeconds = 0.42f;
constexpr float kFrameFadeSeconds = 0.025f;
// 雷：焼けのあと、暗く沈み切るまでの秒。
constexpr float kBoltDarkRise = 0.1f;
// かすめた時の効果の長さ（秒）と、輪の広がる長さ (m)、押された向きの横の動きがこれより小さい時は、傾ける向きを番号で決める。
constexpr float kNearSeconds = 0.42f;
constexpr float kNearRingMeters = 12.0f;
constexpr float kSideMinimum = 0.12f;
// カメラが写した物の UV を収める範囲。
constexpr float kUvMinimum = -1.0f;
constexpr float kUvMaximum = 2.0f;

// 技ごとの形。画面：seconds で消える。色は表示の色。カメラ：push は押された向きへ (m)、首は度。振動：打った瞬間と余韻。
struct Shape {
    float seconds;
    float flow;
    float drag;
    float chroma;
    float dark;
    float edge;
    float desaturate;
    float tremorPixels;
    float burn;
    float frame;
    float frameSeconds;
    float ring;
    float ringMeters;
    Vec3 edgeColor;
    Vec3 burnColor;
    float push;
    float lift;
    float pitch;
    float yaw;
    float roll;
    float fov;
    float punchSeconds;
    float spring;
    float rattle;
    float rattleRate;
    // 衝撃の一枚の、明暗の境（露出済みの線形。雷は、閃光だけが白く残って、体が影絵になる高さにする）。
    float framePivot;
    Feedback::RumblePulseParams rumble;
};

// 衝撃の一枚の、明暗の境（ふだん）と、雷の時。
constexpr float kFramePivot = 0.2f;
constexpr float kBoltFramePivot = 1.5f;

Shape ShapeOf(SerpentBlow kind) {
    Shape s{};
    switch (kind) {
    case SerpentBlow::Bite:
        // 巨大な顎に叩き潰される：画が外へ弾け、視界の縁が潰れ、首が下へ折れて大きく揺り戻す。
        s = {0.8f, 1.0f, 0.0f, 20.0f, 0.26f, 0.95f, 0.45f, 0.0f, 0.7f, 1.0f, 0.06f, 0.9f, 14.0f};
        s.edgeColor = {0.05f, 0.012f, 0.006f};
        s.burnColor = {1.0f, 0.72f, 0.5f};
        s.push = 0.6f;
        s.lift = -0.18f;
        s.pitch = -4.5f;
        s.yaw = 1.5f;
        s.roll = 5.0f;
        s.fov = 9.0f;
        s.punchSeconds = 0.95f;
        s.spring = 2.6f;
        s.rattle = 1.1f;
        s.rattleRate = 24.0f;
        s.rumble = {1.0f, 1.0f, 12, 0.65f, 0.15f, 30};
        s.framePivot = kFramePivot;
        break;
    case SerpentBlow::Dash:
        // はねられる：はねられた向きへ画ごと引きずられ、首が横へ持って行かれる。余韻が長い。
        s = {0.65f, 0.3f, 0.085f, 14.0f, 0.22f, 0.55f, 0.2f, 0.0f, 0.35f, 0.7f, 0.034f, 0.4f, 12.0f};
        s.edgeColor = {0.05f, 0.02f, 0.01f};
        s.burnColor = {1.0f, 0.8f, 0.6f};
        s.push = 0.85f;
        s.lift = 0.1f;
        s.pitch = 1.5f;
        s.yaw = 5.0f;
        s.roll = 7.5f;
        s.fov = 6.0f;
        s.punchSeconds = 0.9f;
        s.spring = 2.2f;
        s.rattle = 0.9f;
        s.rattleRate = 20.0f;
        s.rumble = {1.0f, 0.55f, 10, 0.75f, 0.1f, 42};
        s.framePivot = kFramePivot;
        break;
    case SerpentBlow::Bolt:
        // しびれる：一瞬焼けて、色が抜け、画が左右に割れて細かく震える。カメラは動かさず、震えだけ。
        s = {0.6f, 0.2f, 0.0f, 24.0f, 0.3f, 0.6f, 0.6f, 20.0f, 0.35f, 1.0f, 0.034f, 0.3f, 8.0f};
        s.edgeColor = {0.16f, 0.15f, 0.34f};
        s.burnColor = {0.82f, 0.86f, 1.0f};
        s.lift = -0.1f;
        s.pitch = -1.4f;
        s.roll = 1.0f;
        s.fov = -3.0f;
        s.punchSeconds = 0.6f;
        s.spring = 6.0f;
        s.rattle = 1.5f;
        s.rattleRate = 38.0f;
        s.rumble = {0.45f, 1.0f, 9, 0.05f, 0.85f, 24};
        s.framePivot = kBoltFramePivot;
        break;
    case SerpentBlow::Bomb:
        // 爆ぜる：爆ぜた所から風圧の輪が広がり、画が後ろへ押され、縁が火の色に焼ける。
        s = {0.6f, 0.75f, 0.0f, 10.0f, 0.06f, 0.42f, 0.0f, 0.0f, 1.1f, 0.0f, 0.0f, 1.1f, 9.0f};
        s.edgeColor = {0.85f, 0.26f, 0.05f};
        s.burnColor = {1.0f, 0.62f, 0.3f};
        s.push = 0.35f;
        s.lift = 0.06f;
        s.pitch = 2.2f;
        s.roll = 2.2f;
        s.fov = 5.0f;
        s.punchSeconds = 0.6f;
        s.spring = 4.0f;
        s.rattle = 0.7f;
        s.rattleRate = 26.0f;
        s.rumble = {0.85f, 0.6f, 8, 0.35f, 0.1f, 14};
        break;
    case SerpentBlow::Breath:
        // じりじり焼ける：縁が火の色で締まり、小さく震え続ける（当たり続ける間、重ねて出し直す）。
        s = {0.5f, 0.12f, 0.0f, 4.0f, 0.06f, 0.65f, 0.0f, 0.0f, 0.2f, 0.0f, 0.0f, 0.0f, 1.0f};
        s.edgeColor = {0.9f, 0.3f, 0.05f};
        s.burnColor = {1.0f, 0.6f, 0.3f};
        s.push = 0.05f;
        s.punchSeconds = 0.4f;
        s.spring = 5.0f;
        s.rattle = 0.45f;
        s.rattleRate = 24.0f;
        s.rumble = {0.5f, 0.35f, 8, 0.3f, 0.1f, 14};
        break;
    case SerpentBlow::Body:
        // 弾かれる：重い胴に横から押し退けられる。
        s = {0.45f, 0.15f, 0.04f, 6.0f, 0.12f, 0.4f, 0.1f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
        s.edgeColor = {0.04f, 0.02f, 0.01f};
        s.burnColor = {1.0f, 1.0f, 1.0f};
        s.push = 0.4f;
        s.yaw = 2.0f;
        s.roll = 3.0f;
        s.fov = 2.0f;
        s.punchSeconds = 0.55f;
        s.spring = 3.5f;
        s.rattle = 0.5f;
        s.rattleRate = 22.0f;
        s.rumble = {0.85f, 0.25f, 8, 0.35f, 0.0f, 12};
        break;
    }
    return s;
}

float PowerOf(const SerpentStrikeFeel& feel, SerpentBlow kind) {
    switch (kind) {
    case SerpentBlow::Bite: return feel.bitePower;
    case SerpentBlow::Dash: return feel.dashPower;
    case SerpentBlow::Bolt: return feel.boltPower;
    case SerpentBlow::Bomb: return feel.bombPower;
    case SerpentBlow::Breath: return feel.breathPower;
    case SerpentBlow::Body: return feel.bodyPower;
    }
    return 1.0f;
}

Feedback::RumblePulseParams ScaleRumble(Feedback::RumblePulseParams params, float scale) {
    params.low = Clamp01(params.low * scale);
    params.high = Clamp01(params.high * scale);
    params.tailLow = Clamp01(params.tailLow * scale);
    params.tailHigh = Clamp01(params.tailHigh * scale);
    return params;
}

// 押された向きが、画面の右へどれだけ向くか（-1〜1。まっすぐ前後の時は、番号で左右を決める）。
float SideOf(const CloudMountSpeedFxView& view, Vec3 push, uint32_t serial) {
    const float side = Dot(push, view.right);
    if (std::fabs(side) >= kSideMinimum)
        return side > 0.0f ? 1.0f : -1.0f;
    return (serial & 1u) != 0u ? 1.0f : -1.0f;
}

// 受けた技のカメラの一撃。
void StartBlowPunch(SerpentStrikeFeel& feel, const Shape& shape, float power, const CloudMountSpeedFxView& view,
                    Vec3 push, uint32_t serial) {
    const float scale = std::max(feel.cameraScale, 0.0f) * power;
    if (scale <= 0.0f)
        return;
    const float side = SideOf(view, push, serial);
    Feedback::CameraPunchParams params{};
    params.sourceId = kBlowPunchSource;
    params.priority = kCameraPriority;
    params.seconds = shape.punchSeconds;
    params.springFrequency = shape.spring;
    params.push = VectorMath::Add(Scale(push, shape.push * scale), Vec3{0.0f, shape.lift * scale, 0.0f});
    params.pitchDegrees = shape.pitch * scale;
    params.yawDegrees = shape.yaw * side * scale;
    params.rollDegrees = shape.roll * side * scale;
    params.fovDegrees = shape.fov * scale;
    params.rattleDegrees = shape.rattle * scale;
    params.rattleFrequency = shape.rattleRate;
    Feedback::StartCameraPunch(feel.state.blowPunch, params);
}

// 大砲が当たった時：撃った向きへカメラごと突っ込み、画角が詰まって跳ね上がり、ばねのように戻る。
void StartCannonPunch(SerpentStrikeFeel& feel, SerpentLook& look, const SerpentState& serpent,
                      const CloudMountSpeedFxView& view, bool head) {
    const float share = head ? 1.0f : Clamp01(feel.cannonBodyShare);
    const float scale = std::max(feel.cameraScale, 0.0f) * share;
    if (scale > 0.0f) {
        const Vec3 toward = Normalize(VectorMath::Difference(serpent.hitAt, view.eye), view.forward);
        Feedback::CameraPunchParams params{};
        params.sourceId = kCannonPunchSource;
        params.priority = kCameraPriority;
        params.seconds = std::max(feel.cannonSeconds, 0.05f);
        params.springFrequency = 3.2f;
        params.push = Scale(toward, std::max(feel.cannonPushMeters, 0.0f) * scale);
        params.pitchDegrees = std::max(feel.cannonKickDegrees, 0.0f) * scale;
        params.rollDegrees =
            ((serpent.hitSerial & 1u) != 0u ? 1.0f : -1.0f) * std::max(feel.cannonRollDegrees, 0.0f) * scale;
        params.fovDegrees = -std::max(feel.cannonFovDegrees, 0.0f) * scale;
        params.rattleDegrees = std::max(feel.cannonRattleDegrees, 0.0f) * scale;
        params.rattleFrequency = 27.0f;
        Feedback::StartCameraPunch(feel.state.cannonPunch, params);
    }
    const Feedback::RumblePulseParams rumble{1.0f, 1.0f, std::max(feel.cannonRumbleFrames, 0),
                                             0.7f, 0.2f, std::max(feel.cannonRumbleTailFrames, 0)};
    Feedback::StartRumblePulse(look.state.rumble,
                               ScaleRumble(rumble, std::max(feel.rumbleScale, 0.0f) * (0.4f + 0.6f * share)));
}

// 世界の点を画面へ写す（写せない時は、前の UV のまま）。1 m が画面の高さの何割に写るかを返す。
float Place(const CloudMountSpeedFxView& view, Vec3 at, SerpentStrikeFeelState& state) {
    float u = 0.0f;
    float v = 0.0f;
    float perMeter = 0.0f;
    if (CloudMountSpeedFx::SphereOnScreen(view, at, 1.0f, u, v, perMeter)) {
        state.centerU = std::clamp(u, kUvMinimum, kUvMaximum);
        state.centerV = std::clamp(v, kUvMinimum, kUvMaximum);
        return perMeter;
    }
    return 0.0f;
}

// プレイヤーのまわりを澄ませておく円を、要求へ入れる。
void Guard(const SerpentStrikeFeel& feel, const CloudMountSpeedFxView& view,
           HIKARI::GameProjectActionPostFrameRequest& request) {
    float u = 0.5f;
    float v = 0.5f;
    bool placed = false;
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView object, Player&) {
        HIKARI::GameProjectTransform transform{};
        float radius = 0.0f;
        if (!placed && object.GetWorldTransform(transform))
            placed = CloudMountSpeedFx::SphereOnScreen(
                view, VectorMath::Add(transform.position, Vec3{0.0f, kGuardHeight, 0.0f}), 1.0f, u, v, radius);
    });
    request.values[kGuardSlot] = {u, v, std::max(feel.clearRadius, 1.0e-3f),
                                  placed && feel.clearRadius > 0.0f ? 1.0f : 0.0f};
    request.channelMasks[kGuardSlot] = kX | kY | kZ | kW;
}

// 広がる輪の、いまの半径（画面の高さを 1）。
float RingRadius(float age, float meters, float perMeter) {
    const float left = 1.0f - Clamp01(age / kRingSeconds);
    // 近すぎ・写せない時も、画面の中で広がって見える大きさにする。
    const float full = std::clamp(meters * perMeter, 0.6f, 2.2f);
    return full * (1.0f - left * left * left);
}

// 受けた技の全画面の効果の、このフレームの分を送る。
void SubmitBlow(HIKARI::WorldView& world, const SerpentStrikeFeel& feel, const CloudMountSpeedFxView& view,
                SerpentStrikeFeelState& state) {
    const Shape shape = ShapeOf(state.kind);
    const float power = std::max(feel.screenScale, 0.0f) * std::max(PowerOf(feel, state.kind), 0.0f);
    const float t = state.age;
    const float left = 1.0f - Clamp01(t / std::max(shape.seconds, 0.05f));
    if (power <= 0.0f || left <= 0.0f)
        return;
    const float fast = left * left * left;
    const float slow = left * std::sqrt(left);
    const float perMeter = Place(view, state.at, state);
    HIKARI::GameProjectActionPostFrameRequest request{};
    request.sourceId = kPostSource;
    request.priority = kBlowPostPriority;
    request.values[kFlowSlot] = {Clamp01(shape.flow * power * fast), state.centerU, state.centerV, 0.0f};
    request.channelMasks[kFlowSlot] = kX | kY | kZ;
    // 引きずり：押された向きを画面へ写した向き（下が正）。
    const float right = Dot(state.push, view.right);
    const float up = Dot(state.push, view.up);
    const float flat = std::max(std::hypot(right, up), 1.0e-3f);
    request.values[kDragSlot] = {right / flat, -up / flat, shape.drag * power * fast, shape.chroma * power * slow};
    request.channelMasks[kDragSlot] = kX | kY | kZ | kW;
    // 暗さ：雷は、焼けのあとに沈む。ほかは、打った瞬間がいちばん暗い。
    const float sink = state.kind == SerpentBlow::Bolt ? Smoothstep(Clamp01((t - 0.04f) / kBoltDarkRise)) : 1.0f;
    request.values[kDarkSlot] = {Clamp01(shape.dark * power * slow * sink), Clamp01(shape.edge * power * slow), 0.0f,
                                 Clamp01(shape.desaturate * power * slow * sink)};
    request.channelMasks[kDarkSlot] = kX | kY | kW;
    request.values[kEdgeSlot] = {shape.edgeColor.x, shape.edgeColor.y, shape.edgeColor.z,
                                 shape.tremorPixels * power * slow};
    request.channelMasks[kEdgeSlot] = kX | kY | kZ | kW;
    const float burnLeft = 1.0f - Clamp01(t / kBurnSeconds);
    const float frame = t < shape.frameSeconds ? 1.0f : 1.0f - Clamp01((t - shape.frameSeconds) / kFrameFadeSeconds);
    request.values[kBurnSlot] = {shape.burn * power * burnLeft * burnLeft,
                                 Clamp01(shape.frame * Clamp01(feel.frameScale) * frame),
                                 std::max(shape.framePivot, 1.0e-3f), 0.0f};
    request.channelMasks[kBurnSlot] = kX | kY | (shape.frame > 0.0f ? kZ : 0u);
    request.values[kBurnColorSlot] = {shape.burnColor.x, shape.burnColor.y, shape.burnColor.z, 0.0f};
    request.channelMasks[kBurnColorSlot] = kX | kY | kZ;
    const float ringLeft = 1.0f - Clamp01(t / kRingSeconds);
    request.values[kRingSlot] = {RingRadius(t, shape.ringMeters, perMeter), shape.ring * power * ringLeft, 0.0f, 0.0f};
    request.channelMasks[kRingSlot] = kX | kY;
    Guard(feel, view, request);
    (void)world.GetPresentationVfx().SubmitActionPostProfile(std::string_view(feel.strikeProfile.guid), request);
}

// かすめた時：その所から、風圧の輪と短い流れだけ（画は割らず、暗くもしない。よけた手応え）。
void SubmitNear(HIKARI::WorldView& world, const SerpentStrikeFeel& feel, const CloudMountSpeedFxView& view,
                SerpentStrikeFeelState& state) {
    const float power = std::max(feel.screenScale, 0.0f) * std::max(feel.nearScale, 0.0f) * state.nearPower;
    const float t = state.nearAge;
    const float left = 1.0f - Clamp01(t / kNearSeconds);
    if (power <= 0.0f || left <= 0.0f)
        return;
    const float perMeter = Place(view, state.nearAt, state);
    HIKARI::GameProjectActionPostFrameRequest request{};
    request.sourceId = kPostSource;
    request.priority = kNearPostPriority;
    request.values[kFlowSlot] = {Clamp01(0.7f * power * left * left), state.centerU, state.centerV, 0.0f};
    request.channelMasks[kFlowSlot] = kX | kY | kZ;
    request.values[kDragSlot] = {0.0f, 0.0f, 0.0f, 9.0f * power * left * left};
    request.channelMasks[kDragSlot] = kX | kY | kZ | kW;
    request.values[kDarkSlot] = {0.0f, Clamp01(0.3f * power * left), 0.0f, 0.0f};
    request.channelMasks[kDarkSlot] = kX | kY | kW;
    request.values[kRingSlot] = {RingRadius(t, kNearRingMeters, perMeter), power * left, 0.0f, 0.0f};
    request.channelMasks[kRingSlot] = kX | kY;
    Guard(feel, view, request);
    (void)world.GetPresentationVfx().SubmitActionPostProfile(std::string_view(feel.strikeProfile.guid), request);
}

} // namespace

void SerpentStrikeFx::Step(HIKARI::WorldView& world, const SerpentState* serpent, SerpentLook& look, float unscaledDt) {
    SerpentStrikeFeel* found = nullptr;
    ComponentLookup::ForEachGame<SerpentStrikeFeel>([&](HIKARI::ObjectView, SerpentStrikeFeel& feel) {
        if (found == nullptr)
            found = &feel;
    });
    const float dt = std::max(unscaledDt, 0.0f);
    const bool fighting = serpent != nullptr && serpent->mode == SerpentMode::Arena;
    if (found == nullptr || serpent == nullptr) {
        (void)Feedback::SubmitRumble(world, look.state.rumble, 0.0f, 0.0f, dt);
        return;
    }
    SerpentStrikeFeel& feel = *found;
    SerpentStrikeFeelState& state = feel.state;
    if (!state.synced) {
        state.synced = true;
        state.blowSeen = serpent->blowSerial;
        state.nearSeen = serpent->nearSerial;
        state.hitSeen = serpent->hitSerial;
    }
    HIKARI::GameProjectCameraViewSnapshot snapshot{};
    CloudMountSpeedFxView view{};
    const bool seen = CloudMountSpeedFx::ReadView(world, snapshot, view);
    if (state.blowSeen != serpent->blowSerial) {
        state.blowSeen = serpent->blowSerial;
        const Shape shape = ShapeOf(serpent->blowKind);
        const float power = std::max(PowerOf(feel, serpent->blowKind), 0.0f);
        state.kind = serpent->blowKind;
        state.age = 0.0f;
        state.at = serpent->blowAt;
        state.push = Normalize(serpent->blowPush, Vec3{0.0f, 0.0f, 1.0f});
        state.nearAge = -1.0f;
        StartBlowPunch(feel, shape, power, view, state.push, serpent->blowSerial);
        Feedback::StartRumblePulse(look.state.rumble,
                                   ScaleRumble(shape.rumble, power * std::max(feel.rumbleScale, 0.0f)));
    }
    if (state.nearSeen != serpent->nearSerial) {
        state.nearSeen = serpent->nearSerial;
        // 受けた直後は、かすめた効果で上書きしない。
        if (state.age < 0.0f) {
            state.nearAge = 0.0f;
            state.nearPower = Clamp01(serpent->nearPower);
            state.nearAt = serpent->nearAt;
        }
    }
    if (state.hitSeen != serpent->hitSerial) {
        state.hitSeen = serpent->hitSerial;
        if (serpent->hitStrong)
            StartCannonPunch(feel, look, *serpent, view, serpent->hitHead);
    }

    const bool post = seen && fighting && feel.strikeProfile.IsSet();
    if (state.age >= 0.0f) {
        if (post)
            SubmitBlow(world, feel, view, state);
        state.age += dt;
        if (state.age > ShapeOf(state.kind).seconds)
            state.age = -1.0f;
    }
    if (state.nearAge >= 0.0f) {
        if (post && state.age < 0.0f)
            SubmitNear(world, feel, view, state);
        state.nearAge += dt;
        if (state.nearAge > kNearSeconds)
            state.nearAge = -1.0f;
    }

    HIKARI::Entity camera{};
    ComponentLookup::ForEachGame<Player>(
        [&](HIKARI::ObjectView, Player& player) { camera = PlayerRules::GetCamera(player); });
    (void)Feedback::SubmitCameraPunch(world, state.blowPunch, camera, dt);
    (void)Feedback::SubmitCameraPunch(world, state.cannonPunch, camera, dt);
    const float tremor = fighting ? Clamp01(serpent->tremor) : 0.0f;
    (void)Feedback::SubmitCameraTremor(world, kTremorSource, kCameraPriority, camera,
                                       std::max(feel.tremorDegrees, 0.0f) * std::max(feel.cameraScale, 0.0f) * tremor,
                                       feel.tremorFrequency, state.tremorClock, dt);
    const float steady = std::max(feel.tremorRumble, 0.0f) * std::max(feel.rumbleScale, 0.0f) * tremor;
    (void)Feedback::SubmitRumble(world, look.state.rumble, steady, steady * 0.25f, dt);
}

} // namespace Project_TD2_2
