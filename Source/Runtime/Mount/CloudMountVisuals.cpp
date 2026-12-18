#include "CloudMountVisuals.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "HIKARI/Project/VfxView.h"
#include "HIKARI/Project/WorldView.h"
#include "../Common/FixedTick.h"
#include "../Common/GameLog.h"
#include "../Common/TraceInterval.h"
#include "../Common/VectorMath.h"
#include "../Common/VfxParameters.h"
#include "../Common/VfxPlayback.h"
#include "../Player/Feedback.h"
#include "../Player/PlayerRules.h"
#include "CloudMountArrival.h"
#include "CloudMountComponent.h"
#include "CloudMountPour.h"
#include "CloudMountRules.h"

namespace Project_TD2_2 {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;

// 雲のエフェクト資産の入力（資産側の契約。資産は同じ名前の入力を持つ）。appear＝体の雲の量、speed＝尾の量、
// boost＝吹き出しと金の縁の強さ、scatter＝散る間（bool）、trail＝軌跡の帯の明るさ、swirl＝渦の強さ、
// ring・glow＝着いた時の飾り。
constexpr const char* kAppearInput = "input.appear";
// form＝雲が形になった割合（0〜1）。資産は、体の雲の源（芯・腹・こぶ 4 つ・縁）を、この割合の順に湧かせる
// （雲がまるごと現れずに、芯から少しずつ形になる）。消える時は、逆の順に減る。
constexpr const char* kFormInput = "input.form";
constexpr const char* kSpeedInput = "input.speed";
constexpr const char* kBoostInput = "input.boost";
constexpr const char* kScatterInput = "input.scatter";
constexpr const char* kTrailInput = "input.trail";
constexpr const char* kSwirlInput = "input.swirl";
constexpr const char* kRingInput = "input.ring";
constexpr const char* kGlowInput = "input.glow";
// 飛行の飾りの資産の入力（資産側の契約）。streak＝尾の帯、haze＝空気のゆがみ、cone＝気流の錐。衝撃の輪は kRingInput。
constexpr const char* kStreakInput = "input.streak";
constexpr const char* kHazeInput = "input.haze";
constexpr const char* kConeInput = "input.cone";
using VectorMath::Approach;
using VectorMath::kRadiansPerDegree;
using VectorMath::kTau;
// 上り下りの角度を測る時の水平の速さの下限 (m/s)。止まっている時に角度が飛ばないように。
constexpr float kMinimumHorizontalSpeed = 0.01f;
// 雲のエフェクト資産は、雲の芯（Core）を資産の原点（足元）の下 0.3 m に置く。着いた・散る飾りはここに出す。
constexpr float kCloudCoreDepth = 0.3f;
// 軌跡の帯は、飛び始めのこのフレーム数だけ消しておく（根が足元から飛び始めの所へ移る線を帯にしない）。
constexpr int kTrailDelayFrames = 2;
// 着いた瞬間のカメラの沈みの送り手。優先度はプレイヤーの手応え（300）と同じ段（揺れは足し合わされる）。
constexpr uint64_t kArriveDipSource = 0x5444324D04ull;
constexpr int kArriveDipPriority = 300;

// axis（0＝X、1＝Y、2＝Z）回りに degrees 回す。
HIKARI::GameProjectQuaternion AxisRotation(int axis, float degrees) {
    const float half = degrees * kRadiansPerDegree * 0.5f;
    HIKARI::GameProjectQuaternion rotation{0.0f, 0.0f, 0.0f, std::cos(half)};
    (axis == 0 ? rotation.x : axis == 1 ? rotation.y : rotation.z) = std::sin(half);
    return rotation;
}

// 向き（+Y 回り）、上り下り（局所 +X 回り。前が下がる向きが正）、旋回の傾き（局所 +Z 回り。右旋回で右＝局所 −X が
// 下がる向きが正）の順に掛ける。
HIKARI::GameProjectQuaternion Orientation(float yaw, float pitch, float bank) {
    return VectorMath::Multiply(VectorMath::Multiply(AxisRotation(1, yaw), AxisRotation(0, pitch)),
                                AxisRotation(2, bank));
}

// 体の向き（水平）の角度（度。+Z が 0、+X が 90）。
float FacingYaw(const Player& player) {
    const HIKARI::GameProjectFloat3 facing = PlayerRules::GetFacing(player);
    return std::atan2(facing.x, facing.z) / kRadiansPerDegree;
}

// 一定の速さで target へ寄せる（0〜1 を seconds で動く。0 は一瞬）。
float Ramp(float current, float target, float seconds, float dt) {
    if (seconds <= 0.0f)
        return target;
    const float step = dt / seconds;
    return current < target ? std::min(target, current + step) : std::max(target, current - step);
}

// 進む向きの上り下りの角度（度、下りが正）× 傾ける割合。水平の速さが遅いほど弱める（真上・真下だけの動きでは 0）。
float PathPitch(const CloudMount& mount) {
    const HIKARI::GameProjectFloat3& velocity = mount.velocity;
    const float horizontal = std::hypot(velocity.x, velocity.z);
    const float weight = std::clamp(horizontal / mount.cloudIdleSpeed, 0.0f, 1.0f);
    const float degrees = CloudMountArrival::PitchDegrees(velocity, kMinimumHorizontalSpeed);
    const float limit = mount.cloudPitchMaxDegrees;
    return std::clamp(degrees * mount.cloudPitchFollow * weight, -limit, limit);
}

// 出し入れ・吹き出し・傾き・揺れの時間を 1 描画フレーム進める。召喚中と騎乗中は雲を出し、解除中と乗っていない間は消す。
void Step(CloudMount& mount, float dt) {
    const bool shown = mount.state == CloudMountState::Summoning || mount.state == CloudMountState::Riding;
    // 演出がひょうたんから注ぎ出す間は、cloudAppear を注ぐ長さで進める（注ぎの進み具合。雲の量は、そこから
    // CloudMountPour::Amount が決める）。
    const float appearSeconds =
        shown && mount.scriptPour ? CloudMountPour::AppearSeconds(mount) : mount.cloudAppearSeconds;
    mount.cloudAppear =
        Ramp(mount.cloudAppear, shown ? 1.0f : 0.0f, shown ? appearSeconds : mount.cloudVanishSeconds, dt);
    const CloudMountFlightReadout& flight = mount.flight;
    const float boost = (flight.boosting ? mount.cloudBoostAmount : 0.0f) +
                        flight.boostKick * mount.cloudBoostKickAmount + flight.dive * mount.cloudDiveAmount;
    mount.cloudBoost = Approach(mount.cloudBoost, shown ? boost : 0.0f, mount.cloudBoostSeconds, dt);
    mount.cloudBank = Approach(mount.cloudBank, std::clamp(flight.turn, -1.0f, 1.0f) * mount.cloudBankDegrees,
                               mount.cloudBankSeconds, dt);
    mount.cloudPitch = Approach(mount.cloudPitch, shown ? PathPitch(mount) : 0.0f, mount.cloudPitchSeconds, dt);
    mount.cloudBobTime = std::fmod(mount.cloudBobTime + dt, std::max(mount.cloudBobSeconds, dt));
    mount.cloudHiddenSeconds = mount.cloudAppear > 0.0f ? 0.0f : mount.cloudHiddenSeconds + dt;
}

// 雲の原点（資産の足元）を置く所：体の足元（揺れを除く）。
Vec3 Feet(const CloudMount& mount, Vec3 bodyCenter) {
    return {bodyCenter.x, bodyCenter.y - mount.standOffset - mount.cloudBelowFeet, bodyCenter.z};
}

// 一度きりの飾りを、雲の芯の所に世界の向きのまま出す。
void PlayAccent(HIKARI::WorldView& world, const HIKARI::VfxAsset& asset, Vec3 root, float scale,
                const HIKARI::GameProjectVfxParameterOverrides& parameters) {
    if (!asset.IsSet())
        return;
    HIKARI::GameProjectVfxPlayRequest play{};
    play.asset = VfxPlayback::Reference(asset);
    play.transform.position = {root.x, root.y - kCloudCoreDepth, root.z};
    play.transform.scale = {scale, scale, scale};
    play.loopMode = HIKARI::GameProjectVfxLoopMode::OneShot;
    play.parameters = parameters;
    world.GetVfx().Play(play);
}

void LogEvent(const char* event, const HIKARI::FrameContext& frame, const char* extra) {
    GameLog::InfoBounded<256>("CloudMount", "%s frame=%llu tick=%llu %s", event,
                              static_cast<unsigned long long>(frame.frameIndex),
                              static_cast<unsigned long long>(frame.fixedTickIndex), extra);
}

// 段階の変わり目：乗り始め（乗っていない・解除中から召喚へ）で雲を飛ばし始め、降りた（召喚中・騎乗中から解除・
// 乗っていないへ）時に、雲をその場に残して散らし始める。雲がまだ見えている間に呼び直した時は飛ばさず、その場で
// 湧かせる。
void OnStateChange(HIKARI::WorldView& world, CloudMount& mount, const Player& player,
                   const HIKARI::FrameContext& frame) {
    CloudMountArrivalState& state = mount.arrival;
    const bool wasShown = state.lastState == CloudMountState::Summoning || state.lastState == CloudMountState::Riding;
    const bool shown = mount.state == CloudMountState::Summoning || mount.state == CloudMountState::Riding;
    state.lastState = mount.state;
    char extra[192]{};
    if (shown && !wasShown) {
        const bool stillVisible = mount.cloudAppear > 0.0f;
        state.scatterAge = -1.0f;
        if (mount.scriptPour) {
            // 演出がひょうたんから注ぎ出す雲は飛ばさず、足元に置いたまま、注いだ煙が溜まってから湧かせる。
            state.flying = false;
            state.landedAge = -1.0f;
            CloudMountPour::Begin(mount);
            std::snprintf(extra, sizeof(extra), "fly=0 pour=1 seconds=%.3f",
                          static_cast<double>(CloudMountPour::AppearSeconds(mount)));
        } else if (stillVisible) {
            state.flying = false;
            state.landedAge = -1.0f;
            std::snprintf(extra, sizeof(extra), "fly=0 appear=%.3f", static_cast<double>(mount.cloudAppear));
        } else {
            // 空中（落下の受け止め・持ち上げの無い召喚）では、足元の下へ回り込んで下から受け止める。
            const bool airborne = mount.catching || mount.summonTargetY <= mount.summonStartY;
            CloudMountArrival::Begin(mount, state, PlayerRules::GetFacing(player), airborne);
            std::snprintf(
                extra, sizeof(extra), "fly=1 catch=%d from=(%.2f,%.2f,%.2f) bend=(%.2f,%.2f,%.2f) seconds=%.3f",
                static_cast<int>(state.catching), static_cast<double>(state.from.x), static_cast<double>(state.from.y),
                static_cast<double>(state.from.z), static_cast<double>(state.bend.x), static_cast<double>(state.bend.y),
                static_cast<double>(state.bend.z), static_cast<double>(state.flySeconds));
        }
        LogEvent("CloudArrive", frame, extra);
    } else if (!shown && wasShown) {
        state.flying = false;
        state.landedAge = -1.0f;
        state.scatterAge = 0.0f;
        state.scatterRoot = state.lastTransform;
        PlayAccent(world, mount.disperseEffect, state.scatterRoot.position, 1.0f, {});
        const Vec3& at = state.scatterRoot.position;
        std::snprintf(extra, sizeof(extra), "root=(%.2f,%.2f,%.2f)", static_cast<double>(at.x),
                      static_cast<double>(at.y), static_cast<double>(at.z));
        LogEvent("CloudScatter", frame, extra);
    }
}

// ひょうたんから注ぐ間の変わり目：注ぐ所の域を置いた時と、注ぎ終えた時を記録する。
void LogPour(const CloudMount& mount, bool wasPouring, bool hadField, const HIKARI::FrameContext& frame) {
    if (!hadField && mount.pourVfx.IsValid()) {
        const Vec3& at = mount.pourVfxAt.position;
        char extra[96]{};
        std::snprintf(extra, sizeof(extra), "at=(%.2f,%.2f,%.2f)", static_cast<double>(at.x), static_cast<double>(at.y),
                      static_cast<double>(at.z));
        LogEvent("PourField", frame, extra);
    }
    if (wasPouring && !mount.scriptPour) {
        char extra[96]{};
        std::snprintf(extra, sizeof(extra), "appear=%.3f field=%d accepted=%d", static_cast<double>(mount.cloudAppear),
                      static_cast<int>(mount.pourVfx.IsValid()), static_cast<int>(mount.pourAccepted));
        LogEvent("PourEnd", frame, extra);
    }
}

// 雲が足元に着いた：沈み・膨らみ・向きの戻しを始め、空気のゆがみの輪と、カメラの小さな沈みを出す。
void Land(HIKARI::WorldView& world, CloudMount& mount, Vec3 root, const HIKARI::FrameContext& frame) {
    CloudMountArrivalState& state = mount.arrival;
    state.flying = false;
    state.landedAge = 0.0f;
    state.sinkDepth = state.catching ? mount.summonCatchSinkMeters : mount.summonSinkMeters;
    HIKARI::GameProjectVfxParameterOverrides accent{};
    const float strength = std::max(0.0f, mount.arriveRingStrength);
    VfxParameters::SetColor(accent, kRingInput, {strength, strength, strength});
    VfxParameters::SetColor(accent, kGlowInput, {1.0f, 1.0f, 1.0f});
    PlayAccent(world, mount.arriveEffect, root, std::max(0.0f, mount.arriveRingScale), accent);
    if (mount.summonCameraDip > 0.0f && mount.summonCameraDipSeconds > 0.0f) {
        Feedback::CameraShakeParams dip{};
        dip.sourceId = kArriveDipSource;
        dip.priority = kArriveDipPriority;
        dip.frames = std::max(1, static_cast<int>(std::ceil(mount.summonCameraDipSeconds * FixedTick::kPerSecond)));
        dip.kickDistance = mount.summonCameraDip;
        dip.kickDirection = {0.0f, -1.0f, 0.0f};
        Feedback::StartCameraShake(state.cameraDip, dip);
    }
    char extra[96]{};
    std::snprintf(extra, sizeof(extra), "catch=%d sink=%.3f", static_cast<int>(state.catching),
                  static_cast<double>(state.sinkDepth));
    LogEvent("CloudLand", frame, extra);
}

// 飛んで来る間の根：足元から見た道の位置へ置き、進む向き（体の動きを含む、世界の向き）へ向ける。
HIKARI::GameProjectTransform FlyingPlacement(HIKARI::WorldView& world, CloudMount& mount, Vec3 feet, float dt,
                                             const HIKARI::FrameContext& frame) {
    CloudMountArrivalState& state = mount.arrival;
    state.age += dt;
    ++state.flyFrames;
    const float u = CloudMountArrival::Progress(mount, state);
    const Vec3 root = VectorMath::Add(feet, CloudMountArrival::PathOffset(state, u));
    // 向きは、前のフレームからの根の動き（足元が落ちている分を含む）。飛び始めのフレームは道の向き。
    Vec3 direction = CloudMountArrival::PathDirection(state, u);
    if (state.hasLastRoot && state.flyFrames > 1 && dt > 0.0f) {
        const Vec3 moved = VectorMath::Difference(root, state.lastRoot);
        state.rootSpeed = VectorMath::Length(moved) / dt;
        if (state.rootSpeed > kMinimumHorizontalSpeed)
            direction = moved;
    }
    state.yaw = CloudMountArrival::YawOf(direction);
    state.pitch = CloudMountArrival::PitchOf(direction, mount.cloudPitchMaxDegrees);
    state.trail = state.flyFrames > kTrailDelayFrames ? 1.0f : 0.0f;
    HIKARI::GameProjectTransform transform{};
    transform.position = root;
    transform.rotation = Orientation(state.yaw, state.pitch, 0.0f);
    if (state.age >= state.flySeconds)
        Land(world, mount, root, frame);
    return transform;
}

// 演出がこの描画のフレームの雲の根を決めている（第 3 段階の締めの演出）。
bool ShowRoot(const CloudMount& mount, const HIKARI::FrameContext& frame) {
    return mount.showRootFrame == frame.frameIndex;
}

// 足元に置き、体の向き（水平）へ向け、上り下りと旋回の内側へ傾ける。止まっている時だけ上下に揺らす。着いた直後は
// 雲だけ沈めて戻し、向きを飛んで来た向きから戻す。演出が根を決めている間は、向きと旋回の傾きもその値にする。
HIKARI::GameProjectTransform RidingPlacement(CloudMount& mount, const Player& player, Vec3 feet, float dt, bool shown) {
    CloudMountArrivalState& state = mount.arrival;
    const float horizontal = std::hypot(mount.velocity.x, mount.velocity.z);
    const float idle = 1.0f - std::clamp(horizontal / mount.cloudIdleSpeed, 0.0f, 1.0f);
    const float bob = mount.cloudBobHeight * idle * std::sin(kTau * mount.cloudBobTime / mount.cloudBobSeconds);
    HIKARI::GameProjectTransform transform{};
    transform.position = feet;
    transform.position.y += bob - CloudMountArrival::Sink(mount, state);
    float yaw = shown ? mount.showRootYaw : FacingYaw(player);
    const float bank = shown ? mount.showRootBank : mount.cloudBank;
    float pitch = mount.cloudPitch;
    if (state.landedAge >= 0.0f) {
        const float settle = CloudMountArrival::Settle(mount, state);
        yaw = CloudMountArrival::BlendDegrees(state.yaw, yaw, settle);
        pitch = state.pitch + (pitch - state.pitch) * settle;
        state.landedAge += dt;
    }
    state.trail = Ramp(state.trail, 0.0f, mount.summonTrailFadeSeconds, dt);
    transform.rotation = Orientation(yaw, pitch, bank);
    return transform;
}

// このフレームの根の変換。散っている間は降りた所に留め、飛んで来る間は道の上、ほかは足元。
HIKARI::GameProjectTransform Placement(HIKARI::WorldView& world, CloudMount& mount, const Player& player,
                                       Vec3 bodyCenter, float dt, const HIKARI::FrameContext& frame) {
    CloudMountArrivalState& state = mount.arrival;
    const Vec3 feet = Feet(mount, bodyCenter);
    HIKARI::GameProjectTransform transform{};
    if (state.scatterAge >= 0.0f) {
        state.scatterAge += dt;
        state.trail = 0.0f;
        if (state.scatterAge < mount.disperseHoldSeconds)
            transform = state.scatterRoot;
        else
            state.scatterAge = -1.0f;
    }
    if (state.scatterAge < 0.0f) {
        transform = state.flying ? FlyingPlacement(world, mount, feet, dt, frame)
                                 : RidingPlacement(mount, player, feet, dt, ShowRoot(mount, frame));
        // ひょうたんから注ぎ出した雲は、乗るまでの間だけ足元から上げておく（根は足元の真上のまま。ひょうたんを追わない）。
        transform.position = CloudMountPour::Root(mount, transform.position);
    }
    state.lastRoot = transform.position;
    state.hasLastRoot = true;
    state.lastTransform = transform;
    return transform;
}

// Parameters が積む入力の並び（Trace がこの添字で値を読む）。
constexpr std::size_t kAppearParameter = 0;
constexpr std::size_t kSpeedParameter = 1;
constexpr std::size_t kBoostParameter = 2;
constexpr std::size_t kScatterParameter = 3;
constexpr std::size_t kTrailParameter = 4;

HIKARI::GameProjectVfxParameterOverrides Parameters(const CloudMount& mount) {
    const CloudMountArrivalState& state = mount.arrival;
    const float tail = std::min(mount.flight.speed / mount.cloudTailFullSpeed, mount.cloudTailLimit);
    // 飛んで来る間は雲の量・尾の量・渦を飛来の値にし、着いた後は膨らみの分を足して、渦を余韻に合わせて戻す。
    const float afterglow = state.flying ? 1.0f : CloudMountArrival::Afterglow(mount, state);
    const float amount =
        state.flying ? mount.summonFlyAmount * state.showAmount : 1.0f + mount.summonPuffAmount * afterglow;
    const bool scattering = state.scatterAge >= 0.0f && state.scatterAge < mount.disperseSeconds;
    const float swirl = scattering ? std::max(0.0f, mount.disperseSwirl)
                                   : 1.0f + (std::max(0.0f, mount.summonFlySwirl) - 1.0f) * afterglow;
    const float tailAmount = state.flying ? mount.summonFlyTail : mount.cloudTailAmount * tail;
    const float trail = state.trail * std::max(0.0f, mount.summonTrailAmount) * state.showTrail;
    HIKARI::GameProjectVfxParameterOverrides parameters{};
    VfxParameters::SetFloat(parameters, kAppearInput, CloudMountPour::Amount(mount) * mount.cloudAmount * amount);
    VfxParameters::SetFloat(parameters, kFormInput, VectorMath::Clamp01(CloudMountPour::Amount(mount)));
    VfxParameters::SetFloat(parameters, kSpeedInput, mount.cloudAppear * tailAmount);
    VfxParameters::SetFloat(parameters, kBoostInput, mount.cloudAppear * mount.cloudBoost);
    VfxParameters::SetBool(parameters, kScatterInput, scattering);
    VfxParameters::SetColor(parameters, kTrailInput, {trail, trail, trail});
    VfxParameters::SetFloat(parameters, kSwirlInput, swirl);
    return parameters;
}

void Trace(const CloudMount& mount, const HIKARI::GameProjectVfxParameterOverrides& parameters,
           const HIKARI::GameProjectTransform& transform, const HIKARI::FrameContext& frame) {
    if (!TraceInterval::Due(mount.traceEveryFrames, frame.frameIndex))
        return;
    const CloudMountArrivalState& state = mount.arrival;
    GameLog::InfoBounded<512>(
        "CloudMount",
        "Cloud frame=%llu tick=%llu playing=%d appear=%.3f speedInput=%.3f boostInput=%.3f scatter=%d "
        "trail=%.2f bank=%.2f pitch=%.2f fly=%d age=%.3f rootSpeed=%.1f landed=%.3f sink=%.3f "
        "root=(%.2f,%.2f,%.2f) accepted=%d streak=%.3f haze=%.3f cone=%.3f rings=%d trimAccepted=%d",
        static_cast<unsigned long long>(frame.frameIndex), static_cast<unsigned long long>(frame.fixedTickIndex),
        static_cast<int>(mount.cloudVfx.IsValid()),
        static_cast<double>(parameters.values[kAppearParameter].value.numeric[0]),
        static_cast<double>(parameters.values[kSpeedParameter].value.numeric[0]),
        static_cast<double>(parameters.values[kBoostParameter].value.numeric[0]),
        static_cast<int>(parameters.values[kScatterParameter].value.boolean),
        static_cast<double>(parameters.values[kTrailParameter].value.numeric[0]), static_cast<double>(mount.cloudBank),
        static_cast<double>(mount.cloudPitch), static_cast<int>(state.flying), static_cast<double>(state.age),
        static_cast<double>(state.rootSpeed), static_cast<double>(state.landedAge),
        static_cast<double>(CloudMountArrival::Sink(mount, state)), static_cast<double>(transform.position.x),
        static_cast<double>(transform.position.y), static_cast<double>(transform.position.z),
        static_cast<int>(mount.cloudAccepted), static_cast<double>(mount.trimStreak),
        static_cast<double>(mount.trimHaze), static_cast<double>(mount.trimCone), mount.boostRings,
        static_cast<int>(mount.trimAccepted && mount.trimVfx.IsValid()));
}

// 場面の始めに一度だけ、着いた瞬間の飾りを見えない強さ（輪・光・粒とも 0）で足元に出す。画面のゆがみの合成は初めて
// 使うフレームにシェーダーを作るので（headless で約 150〜180 ms）、最初の召喚で止まらないよう、場面の始めに済ませる。
void Prewarm(HIKARI::WorldView& world, CloudMount& mount, Vec3 root) {
    if (mount.arrival.prewarmed || !mount.arrivePrewarm)
        return;
    mount.arrival.prewarmed = true;
    HIKARI::GameProjectVfxParameterOverrides hidden{};
    VfxParameters::SetColor(hidden, kRingInput, {0.0f, 0.0f, 0.0f});
    VfxParameters::SetColor(hidden, kGlowInput, {0.0f, 0.0f, 0.0f});
    PlayAccent(world, mount.arriveEffect, root, 1.0f, hidden);
}

// 速さが start で 0、full で 1 になる割合（full ≤ start の時は start を超えたら 1）。
float SpeedShare(float speed, float start, float full) {
    if (full <= start)
        return speed > start ? 1.0f : 0.0f;
    return std::clamp((speed - start) / (full - start), 0.0f, 1.0f);
}

// 飛行の飾りの量を 1 描画フレーム進める。騎乗中で、飛んで来ても散ってもいない時だけ速さで出す。ブーストの押し始めに
// 体の中心へ衝撃の輪を出す。
void StepTrims(HIKARI::WorldView& world, CloudMount& mount, Vec3 bodyCenter, float dt,
               const HIKARI::FrameContext& frame) {
    const CloudMountFlightReadout& flight = mount.flight;
    const bool riding =
        mount.state == CloudMountState::Riding && !mount.arrival.flying && mount.arrival.scatterAge < 0.0f;
    const float speed = riding ? flight.speed : 0.0f;
    // 締めの演出が飛び方を決めている間は、尾の帯と気流の錐（白い線）を出さない：カメラが体のまわりを回り込むと、
    // 線が空を横切る描いた線に見える。速さは背景の流れ（追い撮りのぶれ）とカメラで見せる。空気のゆがみは残す。
    const bool lineless = mount.external.ticks > 0 && mount.external.scripted;
    const float streakShare = SpeedShare(speed, mount.trimStreakStartSpeed, mount.trimStreakFullSpeed);
    const float streak = lineless ? 0.0f
                                  : std::max(0.0f, riding && flight.boosting ? mount.trimStreakBoostAmount * streakShare
                                                                             : mount.trimStreakAmount * streakShare);
    const float haze =
        std::max(0.0f, mount.trimHazeAmount) * SpeedShare(speed, mount.trimHazeStartSpeed, mount.trimHazeFullSpeed);
    const float cone = lineless ? 0.0f
                                : std::max(0.0f, mount.trimConeAmount) *
                                      SpeedShare(speed, mount.trimConeStartSpeed, mount.trimConeFullSpeed);
    const auto step = [&](float current, float target) {
        return Approach(current, target, target > current ? mount.trimRiseSeconds : mount.trimFallSeconds, dt);
    };
    mount.trimStreak = step(mount.trimStreak, streak);
    mount.trimHaze = step(mount.trimHaze, haze);
    mount.trimCone = step(mount.trimCone, cone);
    const bool boosting = riding && flight.boosting;
    if (boosting && !mount.trimWasBoosting && mount.boostRingEffect.IsSet()) {
        HIKARI::GameProjectVfxPlayRequest play{};
        play.asset = VfxPlayback::Reference(mount.boostRingEffect);
        play.transform.position = bodyCenter;
        const float scale = std::max(0.0f, mount.boostRingScale);
        play.transform.scale = {scale, scale, scale};
        play.loopMode = HIKARI::GameProjectVfxLoopMode::OneShot;
        const float strength = std::max(0.0f, mount.boostRingStrength);
        VfxParameters::SetColor(play.parameters, kRingInput, {strength, strength, strength});
        const bool accepted = world.GetVfx().Play(play).IsValid();
        ++mount.boostRings;
        char extra[96]{};
        std::snprintf(extra, sizeof(extra), "speed=%.1f accepted=%d count=%d", static_cast<double>(flight.speed),
                      static_cast<int>(accepted), mount.boostRings);
        LogEvent("BoostRing", frame, extra);
    }
    mount.trimWasBoosting = boosting;
}

HIKARI::GameProjectVfxParameterOverrides TrimParameters(const CloudMount& mount) {
    HIKARI::GameProjectVfxParameterOverrides parameters{};
    VfxParameters::SetColor(parameters, kStreakInput, {mount.trimStreak, mount.trimStreak, mount.trimStreak});
    // ゆがみの色：R＝強さの倍率、B＝1（貼図の向きを使う）のまま。
    VfxParameters::SetColor(parameters, kHazeInput, {mount.trimHaze, 1.0f, 1.0f});
    VfxParameters::SetColor(parameters, kConeInput, {mount.trimCone, mount.trimCone, mount.trimCone});
    return parameters;
}

// 飛行の飾りを雲の根と同じ変換で出し続ける（場面の作り直しで消えたら出し直す）。
void UpdateTrims(HIKARI::WorldView& world, CloudMount& mount, const HIKARI::GameProjectTransform& transform) {
    if (!mount.trimEffect.IsSet())
        return;
    const HIKARI::GameProjectVfxParameterOverrides parameters = TrimParameters(mount);
    const bool playing = mount.trimVfx.IsValid();
    mount.trimAccepted = VfxPlayback::PlayOrUpdate(world, mount.trimVfx, mount.trimEffect, transform, parameters);
    if (playing && !mount.trimAccepted)
        mount.trimVfx = {};
}

void Stop(HIKARI::WorldView& world, CloudMount& mount) {
    if (mount.cloudVfx.IsValid())
        world.GetVfx().Stop(mount.cloudVfx);
    mount.cloudVfx = {};
    if (mount.trimVfx.IsValid())
        world.GetVfx().Stop(mount.trimVfx);
    mount.trimVfx = {};
}

} // namespace

void CloudMountVisuals::Update(HIKARI::WorldView& world, HIKARI::ObjectView body, CloudMount& mount,
                               const Player& player, const HIKARI::FrameContext& frame) {
    // 雲の流れ（エフェクト）はゲーム時間で進むので、出し入れ・揺れ・飛来もゲーム時間で進める。
    const float dt = std::max(0.0f, frame.gameDt);
    // 段階の変わり目は、出し入れを進める前に見る（呼び直した時に、雲がまだ見えていたかを前のフレームの値で決める）。
    if (mount.state != mount.arrival.lastState)
        OnStateChange(world, mount, player, frame);
    Step(mount, dt);
    // カメラの沈みは、停止中も実時間で戻す。
    Feedback::SubmitCameraShake(world, mount.arrival.cameraDip, PlayerRules::GetCamera(player),
                                std::max(0.0f, frame.unscaledDt));
    HIKARI::GameProjectTransform bodyTransform{};
    // 演出が開ける場面（waitForScript）では、演出が雲を呼ぶか乗せるまで、雲のエフェクトを出さない。中が空の雲の域も
    // 眠らず（速さだけの源も流し込みとみなされる）、同じ画面に出せる流体の域（画質 High で 8）を 1 つ埋めて、攻撃の
    // エフェクトの域を落とさせるため。着いた瞬間の飾りの先の用意（Prewarm）だけは、場面の始めに済ませる。
    const bool dormant = mount.waitForScript && !mount.scriptOpen && mount.state == CloudMountState::None;
    // 外から休ませている間（parkTicks）は、出したままにしない（消えかけ・散る途中は残す）。
    const bool keep = mount.cloudKeepAlive && mount.parkTicks <= 0;
    const bool wanted =
        mount.cloudEffect.IsSet() && !dormant &&
        (keep || mount.cloudHiddenSeconds < mount.cloudLingerSeconds || mount.arrival.scatterAge >= 0.0f);
    if (!wanted || !body.GetWorldTransform(bodyTransform)) {
        if (dormant && mount.cloudEffect.IsSet() && body.GetWorldTransform(bodyTransform))
            Prewarm(world, mount, bodyTransform.position);
        if (mount.cloudVfx.IsValid())
            LogEvent("CloudVfxStop", frame, dormant ? "dormant=1" : "dormant=0");
        Stop(world, mount);
        return;
    }
    // 雲は体が描かれる位置（tick の間の補間）に付ける。tick ごとの段の位置に付けると、描画が tick より速い時に雲が
    // 止まる・跳ぶを繰り返し、流体の域の速さ（相対風）の見積もりも揺れて、雲と尾ががくつく。
    // 演出が根を決めている間は、描画の時刻のその位置に置く（固定 tick の体は舞台から少し遅れて付いて来るだけ）。
    bodyTransform.position = ShowRoot(mount, frame) ? mount.showRootCenter
                                                    : PlayerRules::PresentedPosition(player, bodyTransform.position,
                                                                                     frame.fixedInterpolationAlpha);
    const bool wasPouring = mount.scriptPour;
    const bool hadPourField = mount.pourVfx.IsValid();
    CloudMountPour::Step(world, body, mount, Feet(mount, bodyTransform.position), AxisRotation(1, FacingYaw(player)),
                         dt);
    LogPour(mount, wasPouring, hadPourField, frame);
    const HIKARI::GameProjectTransform transform = Placement(world, mount, player, bodyTransform.position, dt, frame);
    const HIKARI::GameProjectVfxParameterOverrides parameters = Parameters(mount);
    const bool playing = mount.cloudVfx.IsValid();
    mount.cloudAccepted = VfxPlayback::PlayOrUpdate(world, mount.cloudVfx, mount.cloudEffect, transform, parameters);
    if (!playing && mount.cloudVfx.IsValid()) {
        char extra[64]{};
        std::snprintf(extra, sizeof(extra), "state=%d accepted=%d", static_cast<int>(mount.state),
                      static_cast<int>(mount.cloudAccepted));
        LogEvent("CloudVfxStart", frame, extra);
    }
    if (!playing)
        Prewarm(world, mount, transform.position);
    else if (!mount.cloudAccepted)
        // 受け付けられない再生（場面の作り直しなどで消えた）は手放し、次のフレームに出し直す。
        mount.cloudVfx = {};
    StepTrims(world, mount, bodyTransform.position, dt, frame);
    UpdateTrims(world, mount, transform);
    Trace(mount, parameters, transform, frame);
}

} // namespace Project_TD2_2
