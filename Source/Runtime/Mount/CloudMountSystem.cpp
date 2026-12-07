#include "CloudMountSystem.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Project/CameraViewSnapshot.h"
#include "../Common/ComponentLookup.h"
#include "../Common/FixedTick.h"
#include "../Common/GameLog.h"
#include "../Common/GameSession.h"
#include "../Common/TraceInterval.h"
#include "../Common/VectorMath.h"
#include "../Player/Feedback.h"
#include "../Player/FeedbackCamera.h"
#include "../Common/PlayerMotion.h"
#include "../Player/PlayerRules.h"
#include "CloudMountCamera.h"
#include "CloudMountComponent.h"
#include "CloudMountRules.h"
#include "CloudMountSpeedFx.h"
#include "CloudMountVisuals.h"

namespace Project_TD2_2 {
namespace {

using ComponentLookup::ForEachOnObject;

using Vec3 = HIKARI::GameProjectFloat3;

// 競合の優先順位と識別子はゲームの規則であり、見た目の調整値ではない。
constexpr uint64_t kMotionSource = 0x5444324D01ull;
// プレイヤーの移動（300）より上。
constexpr int kMotionPriority = 310;
// ブースト中の震えと動きのぼかしの送り手。優先度はプレイヤーの手応え（300）と同じ段（揺れは足し合わされ、ぼかしは
// この送り手だけ）。
constexpr uint64_t kShakeSource = 0x5444324D02ull;
constexpr uint64_t kBlurSource = 0x5444324D03ull;
constexpr int kCameraEffectPriority = 300;
// 速度感の全画面の効果の送り手（Action Post の経路はこの送り手だけが使う。優先度は競う相手が無いので 0）。
constexpr uint64_t kSpeedFxSource = 0x5444324D04ull;
constexpr int kSpeedFxPriority = 0;
// 効果資産 FlightSpeed.hposteffect の、コードが毎フレーム送る値の置き場所（資産の params と同じ slot・channel）。
// slot 0：x 強さ・y と z 流れの中心（UV）。slot 1：x と y 体を守る楕円の中心（UV）・z 半径（画面の高さを 1）・w 有効。
// ほかの slot は資産（プロファイル）の値のまま（channel の印 0 は資産の値を残す）。
constexpr uint32_t kSpeedFxFrameSlot = 0u;
constexpr uint32_t kSpeedFxFrameMask = 1u | 2u | 4u;
constexpr uint32_t kSpeedFxGuardSlot = 1u;
constexpr uint32_t kSpeedFxGuardMask = 1u | 2u | 4u | 8u;
// 流れの中心を進む向きから決める時の速さの下限 (m/s)。これより遅いと前の中心のまま。
constexpr float kSpeedFxMinimumHeadingSpeed = 0.5f;
// 確かめのログで進む向きを遠くの点として SDK の写し方と突き合わせる時の距離 (m)。
constexpr float kSpeedFxProbeDistance = 1000.0f;
// 震えを続ける間、弱まりを割り戻す時の包絡の下限（割り算が大きくなりすぎないように）。
constexpr float kMinimumShakeEnvelope = 0.05f;
// 騎乗中は毎 tick ソルバーの跳躍として出す時の初速 (m/s)。初速は同じ tick の重力の差し替えで打ち消すので、
// 正の値なら何でもよい（縦の速さは変わらない）。
constexpr float kRideJumpSpeed = 1.0f;
// 提出する落下の速さの上限を、下降の速さよりこれだけ大きくする (m/s)。上限で縦の速さが切られないようにする。
constexpr float kFallSpeedMargin = 1.0f;

using GameSession::IsPlaying;
using GameSession::ReadAction;

// CloudMount と、同じ物体の Player の組ごとに callback(object, mount, player) を呼ぶ。Player が無ければ何もしない。
template <class Callback>
void ForEachRider(Callback&& callback) {
    ComponentLookup::ForEachGame<CloudMount>([&](HIKARI::ObjectView object, CloudMount& mount) {
        ForEachOnObject<Player>(object, [&](HIKARI::ObjectView, Player& player) { callback(object, mount, player); });
    });
}

void Log(HIKARI::ObjectView object, const CloudMount& mount, const char* event, uint64_t tick, const char* extra = "") {
    HIKARI::GameProjectTransform transform{};
    object.GetWorldTransform(transform);
    GameLog::InfoBounded<256>("CloudMount", "%s tick=%llu state=%s position=(%.3f,%.3f,%.3f) %s", event,
                              static_cast<unsigned long long>(tick), CloudMountRules::StateName(mount.state),
                              static_cast<double>(transform.position.x), static_cast<double>(transform.position.y),
                              static_cast<double>(transform.position.z), extra);
}

// 足元の地面を真下へ探し、見つかれば高さを返す。自分の体は除く。
bool FindGroundBelow(HIKARI::WorldView& world, HIKARI::ObjectView object, Vec3 center, float reach, float& outY) {
    HIKARI::GameProjectPhysicsRaycastQuery query{};
    query.origin = center;
    query.direction = {0.0f, -1.0f, 0.0f};
    query.maxDistance = reach;
    query.filter.ignoredObjectHandle = object.GetHandle().value;
    query.filter.includeTriggers = 0;
    HIKARI::GameProjectPhysicsHit hit{};
    if (reach <= 0.0f || !world.GetPhysicsQueries().Raycast(query, hit))
        return false;
    outY = hit.position.y;
    return true;
}

// 召喚を始める（乗っていない時と、解除中に押し直した時）。持ち上げる高さは足元の地面から決める。
void StartSummon(HIKARI::WorldView& world, HIKARI::ObjectView object, CloudMount& mount, uint64_t tick) {
    HIKARI::GameProjectTransform transform{};
    object.GetWorldTransform(transform);
    float groundY = 0.0f;
    const bool hasGround = FindGroundBelow(world, object, transform.position,
                                           mount.standOffset + std::max(0.0f, mount.summonGroundReach), groundY);
    CloudMountRules::BeginSummon(mount, transform.position.y, hasGround, groundY);
    char extra[160]{};
    std::snprintf(extra, sizeof(extra), "from=%.3f target=%.3f ground=%d groundY=%.3f standOffset=%.3f",
                  static_cast<double>(mount.summonStartY), static_cast<double>(mount.summonTargetY),
                  static_cast<int>(hasGround), static_cast<double>(groundY), static_cast<double>(mount.standOffset));
    Log(object, mount, "Summon", tick, extra);
}

// Mount が押された：乗る・降りるを切り替える。
void Toggle(HIKARI::WorldView& world, HIKARI::ObjectView object, CloudMount& mount, Player& player, uint64_t tick) {
    const CloudMountState next = CloudMountRules::NextOnToggle(mount.state);
    if (next == CloudMountState::Dismissing) {
        // 外からの制限（第 3 段階）の間は降りられない。
        if (mount.external.ticks > 0 && mount.external.blockDismount) {
            Log(object, mount, "DismountBlocked", tick);
            return;
        }
        CloudMountRules::Enter(mount, CloudMountState::Dismissing);
        Log(object, mount, "Dismiss", tick);
        return;
    }
    if (mount.state == CloudMountState::None) {
        // 歩いていた横の勢いは残して飛び始める（乗る時に歩きの速度は消える）。
        const Vec3 walk = PlayerRules::GetMoveVelocity(player);
        if (!PlayerRules::BeginRide(player)) {
            char extra[64]{};
            std::snprintf(extra, sizeof(extra), "playerState=%d", static_cast<int>(PlayerRules::GetState(player)));
            Log(object, mount, "MountRefused", tick, extra);
            return;
        }
        mount.velocity = {walk.x, 0.0f, walk.z};
    }
    StartSummon(world, object, mount, tick);
}

// 落下を受け止める：乗っていない時、足場を離れて catchFallMeters 落ちたら自動で召喚する。プレイヤーが通常の状態で
// なければ（吹っ飛びで縁から落ちた時の吹っ飛び・ダウン・起き上がりの間など）乗れないので、次の tick にまた試す。
void TryCatch(HIKARI::WorldView& world, HIKARI::ObjectView object, CloudMount& mount, Player& player, uint64_t tick) {
    HIKARI::GameProjectTransform transform{};
    object.GetWorldTransform(transform);
    if (!CloudMountRules::ShouldCatch(mount, transform.position.y))
        return;
    HIKARI::GameProjectKinematicState state{};
    const float fallSpeed =
        world.GetMotion().GetKinematicState(object.GetHandle().value, state) ? std::max(0.0f, -state.velocity.y) : 0.0f;
    // 空中の横の勢いは残して受け止める（乗る時に歩きの速度は消える）。
    const Vec3 drift = PlayerRules::GetMoveVelocity(player);
    if (!PlayerRules::BeginRide(player))
        return;
    const float fallen = mount.fallPeakY - transform.position.y;
    CloudMountRules::BeginCatch(mount, transform.position.y, fallSpeed, drift);
    char extra[128]{};
    std::snprintf(extra, sizeof(extra), "fallen=%.3f fallSpeed=%.3f brake=%.3f", static_cast<double>(fallen),
                  static_cast<double>(fallSpeed), static_cast<double>(mount.catchBrakeLeft));
    Log(object, mount, "Catch", tick, extra);
}

// 乗る・降りるを決める。PlayerSystem の PreFixedUpdate（状態の F を進める・先行入力）の後、FixedUpdate の前。
void StepState(HIKARI::WorldView& world, HIKARI::ObjectView object, CloudMount& mount, Player& player, uint64_t tick) {
    HIKARI::GameProjectTransform transform{};
    object.GetWorldTransform(transform);
    // 被弾・死亡で Ride でなくなった：雲は消え、いつもの被弾の動きは PlayerSystem が出す。この後の落下は受け止める。
    // 演出が呼んだ雲が、まだ乗っていないプレイヤーを待っている間は除く。
    if (CloudMountRules::IsMounted(mount) && !mount.scriptWaiting && !PlayerRules::IsRiding(player)) {
        char extra[64]{};
        std::snprintf(extra, sizeof(extra), "playerState=%d", static_cast<int>(PlayerRules::GetState(player)));
        CloudMountRules::Enter(mount, CloudMountState::None);
        CloudMountRules::OnDismounted(mount, transform.position.y, false);
        Log(object, mount, "Interrupted", tick, extra);
    }
    const CloudMountState next = CloudMountRules::TimedNext(mount);
    if (next != mount.state) {
        CloudMountRules::Enter(mount, next);
        if (next == CloudMountState::None) {
            // 降りた：この tick から PlayerSystem がいつもの重力で動かす。
            PlayerRules::EndRide(player);
            CloudMountRules::OnDismounted(mount, transform.position.y, true);
            Log(object, mount, "End", tick);
        } else {
            Log(object, mount, "Ride", tick);
        }
    }
    if (mount.mountPressed) {
        mount.mountPressed = false;
        Toggle(world, object, mount, player, tick);
    }
    if (CloudMountRules::IsUsable(mount))
        TryCatch(world, object, mount, player, tick);
    // 外からの制限は、入れた側が入れ直さなければ切れる（この tick の飛行までは掛ける）。
    mount.external.ticks = std::max(0, mount.external.ticks - 1);
}

void Trace(HIKARI::ObjectView object, const CloudMount& mount, const HIKARI::GameProjectKinematicState& state,
           uint64_t tick) {
    if (!TraceInterval::Due(mount.traceEveryFrames, tick))
        return;
    HIKARI::GameProjectTransform transform{};
    object.GetWorldTransform(transform);
    GameLog::InfoBounded<512>(
        "CloudMount",
        "Trace tick=%llu state=%s frame=%d position=(%.4f,%.4f,%.4f) velocity=(%.4f,%.4f,%.4f) "
        "solverVelocityY=%.4f vertical=%.4f gravity=%.3f grounded=%d groundNormalY=%.3f hitWall=%d maxHits=%d "
        "accepted=%d speed=%.4f boost=%d kick=%.3f turn=%.4f dive=%.4f overspeed=%.4f achieved=%.4f exhausted=%d "
        "skim=%d",
        static_cast<unsigned long long>(tick), CloudMountRules::StateName(mount.state), mount.stateFrame,
        static_cast<double>(transform.position.x), static_cast<double>(transform.position.y),
        static_cast<double>(transform.position.z), static_cast<double>(mount.velocity.x),
        static_cast<double>(mount.velocity.y), static_cast<double>(mount.velocity.z),
        static_cast<double>(state.velocity.y), static_cast<double>(mount.submittedVertical),
        static_cast<double>(mount.submittedGravity), static_cast<int>(state.grounded),
        static_cast<double>(state.groundNormal.y), static_cast<int>(state.hitWall),
        static_cast<int>(state.maximumHitsExceeded), static_cast<int>(mount.motionAccepted),
        static_cast<double>(mount.flight.speed), static_cast<int>(mount.flight.boosting),
        static_cast<double>(mount.flight.boostKick), static_cast<double>(mount.flight.turn),
        static_cast<double>(mount.flight.dive), static_cast<double>(mount.flight.overspeed),
        static_cast<double>(mount.achievedSpeed), static_cast<int>(mount.boostExhausted),
        static_cast<int>(mount.flight.groundSkim));
}

// 乗っていない間：立った時の体の中心から足元までの高さを測る（召喚の高さと雲の位置に使う）。
void MeasureStandOffset(CloudMount& mount, const HIKARI::GameProjectKinematicState& state) {
    if (state.groundState != HIKARI::GameProjectGroundState::OnGround)
        return;
    const float offset = state.pose.position.y - state.groundPosition.y;
    if (std::isfinite(offset) && offset > 0.0f)
        mount.standOffset = offset;
}

// ブーストの 1 固定 tick：精力の残りでブーストできるかを決め、ブースト中は精力を使う（PlayerRules を通す）。
// 尽きた tick まではブーストし、入力を離すまでブーストしない（走りと同じ決まり）。
void StepBoost(HIKARI::ObjectView object, CloudMount& mount, Player& player, const HIKARI::FrameContext& frame) {
    const bool unlimited = mount.boostStaminaPerSecond <= 0.0f;
    const bool changed = CloudMountRules::StepBoost(mount, unlimited || PlayerRules::GetStamina(player) > 0.0f);
    if (mount.flight.boosting && !unlimited &&
        !PlayerRules::DrainStamina(player, mount.boostStaminaPerSecond, frame.fixedDt))
        CloudMountRules::ExhaustBoost(mount);
    if (!changed)
        return;
    char extra[96]{};
    std::snprintf(extra, sizeof(extra), "stamina=%.3f exhausted=%d",
                  static_cast<double>(PlayerRules::GetStamina(player)), static_cast<int>(mount.boostExhausted));
    Log(object, mount, mount.flight.boosting ? "BoostStart" : "BoostEnd", frame.fixedTickIndex, extra);
}

// 騎乗中の 1 固定 tick の運動。縦の速さは、跳躍の初速とこの tick の重力の差し替えで決める（ソルバーは提出した速度の
// 縦を使わない）。
void StepFlight(HIKARI::WorldView& world, HIKARI::ObjectView object, CloudMount& mount, Player& player,
                const HIKARI::FrameContext& frame) {
    HIKARI::GameProjectKinematicState state{};
    const bool hasState = world.GetMotion().GetKinematicState(object.GetHandle().value, state);
    const float dt = frame.fixedDt;
    HIKARI::GameProjectTransform transform{};
    object.GetWorldTransform(transform);
    CloudMountRules::RecordPosition(mount, transform.position, dt);
    if (!CloudMountRules::IsMounted(mount)) {
        if (hasState) {
            MeasureStandOffset(mount, state);
            CloudMountRules::TrackFall(mount, state.grounded != 0u, transform.position.y);
        }
        return;
    }
    if (!PlayerRules::IsRiding(player))
        return;
    // 演出が飛び方を決めている間は、ブーストを入力から決めない（見た目は演出が入れ切りする）。
    const bool scripted = CloudMountRules::Scripted(mount);
    if (!scripted)
        StepBoost(object, mount, player, frame);
    CloudMountRules::StepFlight(mount, PlayerRules::GetCameraLook(player), transform.position, dt);
    const Vec3 scriptFacing = mount.external.scriptFacing;
    const bool faceScript = scripted && VectorMath::Length(scriptFacing) > 0.0f;
    PlayerRules::FaceDirection(player, faceScript ? scriptFacing
                                                  : CloudMountRules::TurnFacing(PlayerRules::GetFacing(player),
                                                                                mount.velocity, mount.turnSpeed, dt));
    // 毎 tick 跳躍として出すので、ソルバーが重力を足す前の縦の速さは「初速＋（地面に着いていれば）地面の縦の速さ」。
    // 前の tick の速さには寄らない。
    const bool grounded = hasState && state.grounded != 0u;
    const float vertical =
        CloudMountRules::ApplyGroundSkim(mount, CloudMountRules::VerticalSpeed(mount, dt), grounded, dt);
    const float baseVertical = kRideJumpSpeed + (grounded ? state.groundVelocity.y : 0.0f);
    const float gravity = CloudMountRules::GravityForVerticalSpeed(vertical, baseVertical, dt);

    HIKARI::GameProjectKinematicMove move{};
    move.objectHandle = object.GetHandle().value;
    move.sourceId = kMotionSource;
    move.fixedTickIndex = frame.fixedTickIndex;
    move.priority = kMotionPriority;
    move.horizontalVelocity = {mount.velocity.x, 0.0f, mount.velocity.z};
    move.maximumFallSpeed = std::max(PlayerRules::GetMaximumFallSpeed(player), -vertical + kFallSpeedMargin);
    move.hasDesiredRotation = 1;
    move.desiredRotation = PlayerMotion::YawRotation(PlayerRules::GetFacing(player));
    // 跳躍の間は、地面の上を歩く時の決まり（段差を上る・床へ吸い付く・縁から落ちない）が切れる。地面すれすれを
    // 飛んでも崖の縁で止められず、そのまま外へ飛び出せる。地形・物との当たりはそのまま。
    move.jumpRequested = 1;
    move.jumpSpeed = kRideJumpSpeed;
    move.allowJumpWithoutGroundContact = 1;
    HIKARI::GameProjectKinematicMoveOptions options{};
    options.overrideVerticalGravity = 1;
    options.verticalGravityAcceleration = gravity;
    mount.motionAccepted = world.GetMotion().SubmitKinematicMoveWithOptions(move, options);
    mount.submittedVertical = vertical;
    mount.submittedGravity = gravity;
    Trace(object, mount, state, frame.fixedTickIndex);
    CloudMountRules::AdvanceFrame(mount);
}

// ブースト中だけの細かい震え（Player/Feedback の揺れ）。続ける間は、位相が飛ばないよう 1 周期ずつ時間を巻き戻し、
// 弱まった分を揺れ幅で割り戻して一定に保つ。離すと、そのまま cameraBoostShakeFadeSeconds で消えていく。
// 出した揺れのずれの大きさ (m) を返す（出していなければ 0）。
float StepBoostShake(HIKARI::WorldView& world, CloudMount& mount, const Player& player, float dt) {
    Feedback::CameraShake& shake = mount.cameraShake;
    if (mount.flight.boosting && mount.cameraBoostShake > 0.0f && mount.cameraBoostShakeFrequency > 0.0f) {
        const float period = 1.0f / mount.cameraBoostShakeFrequency;
        // 1 周期より短いと、巻き戻す前に消えてしまう。
        const float fade = std::max(mount.cameraBoostShakeFadeSeconds, period);
        if (!shake.active) {
            Feedback::CameraShakeParams params{};
            params.sourceId = kShakeSource;
            params.priority = kCameraEffectPriority;
            params.frames = std::max(1, static_cast<int>(std::ceil(fade * FixedTick::kPerSecond)));
            params.amplitude = mount.cameraBoostShake;
            params.frequency = mount.cameraBoostShakeFrequency;
            Feedback::StartCameraShake(shake, params);
        }
        Feedback::SustainCameraShake(shake, period, mount.cameraBoostShake, mount.cameraBoostShakeFrequency,
                                     kMinimumShakeEnvelope);
    }
    HIKARI::GameProjectFloat3 offset{};
    if (!Feedback::SubmitCameraShake(world, shake, PlayerRules::GetCamera(player), dt, &offset))
        return 0.0f;
    return std::hypot(offset.x, offset.y);
}

// 動きのぼかしと震え。姿勢には触れず（姿勢は PlayerCamera が出す）、その上に掛ける。降りた後も消え終わるまで出す。
void SubmitCameraEffects(HIKARI::WorldView& world, CloudMount& mount, const Player& player,
                         const HIKARI::FrameContext& frame) {
    const float dt = std::max(0.0f, frame.unscaledDt);
    const float weight = CloudMountCamera::StepBlur(mount, dt);
    bool blurAccepted = false;
    if (weight > 0.0f && mount.cameraBlurShutterDegrees > 0.0f) {
        const uint64_t camera = FeedbackCamera::Resolve(world, PlayerRules::GetCamera(player));
        blurAccepted = camera != 0 &&
                       Feedback::SubmitMotionBlur(world, kBlurSource, kCameraEffectPriority, weight,
                                                  mount.cameraBlurShutterDegrees, mount.cameraBlurMaxPixels, camera);
    }
    const float shake = StepBoostShake(world, mount, player, dt);
    if (mount.traceEveryFrames <= 0 || (weight <= 0.0f && shake <= 0.0f))
        return;
    GameLog::InfoBounded<160>("CloudMount", "CameraFx frame=%llu blur=%.4f blurAccepted=%d shake=%.5f",
                              static_cast<unsigned long long>(frame.frameIndex), static_cast<double>(weight),
                              static_cast<int>(blurAccepted), static_cast<double>(shake));
}

// 直前に描いたフレームのカメラ（姿勢・画角・横縦比）。描いたことが無ければ false。
bool ReadSpeedFxView(HIKARI::WorldView& world, HIKARI::GameProjectCameraViewSnapshot& snapshot,
                     CloudMountSpeedFxView& view) {
    if (!world.GetCamera().TryGetViewSnapshot(snapshot))
        return false;
    const auto& pose = snapshot.pose;
    const Vec3 zero{};
    const Vec3 forward = VectorMath::Normalize(VectorMath::Difference(pose.target, pose.eye), zero);
    const Vec3 up = pose.up;
    // 画面の右＝前 × 上、画面の上＝右 × 前（前が +Z の時、右は −X）。SDK の ProjectWorldToScreen と同じ点に写ることを
    // 確かめのログ（probeHeading・probeGuard）で確かめた。
    const Vec3 right = VectorMath::Normalize(VectorMath::Cross(forward, up), zero);
    const Vec3 screenUp = VectorMath::Cross(right, forward);
    const float fov = snapshot.lens.verticalFovRadians;
    if ((forward.x == 0.0f && forward.y == 0.0f && forward.z == 0.0f) ||
        (right.x == 0.0f && right.y == 0.0f && right.z == 0.0f) || !(fov > 0.0f) || !(snapshot.aspectRatio > 0.0f))
        return false;
    view.eye = pose.eye;
    view.forward = forward;
    view.right = right;
    view.up = screenUp;
    view.tanHalfFov = std::tan(fov * 0.5f);
    view.aspect = snapshot.aspectRatio;
    return true;
}

// SDK の写し方（確かめ用）：世界の点の、場面の描画範囲の中の UV。写せなければ (-1,-1)。
void ProbeOnScreen(const HIKARI::GameProjectCameraViewSnapshot& snapshot, Vec3 point, float& u, float& v) {
    u = v = -1.0f;
    HIKARI::GameProjectWorldToScreenResult result{};
    if (!HIKARI::ProjectWorldToScreen(snapshot, point, HIKARI::GameProjectScreenCoordinateSpace::PhysicalOutputPixels,
                                      result))
        return;
    const auto& rect = snapshot.sceneContentPhysical;
    const float width = rect.right - rect.left;
    const float height = rect.bottom - rect.top;
    if (width <= 0.0f || height <= 0.0f)
        return;
    u = (result.x - rect.left) / width;
    v = (result.y - rect.top) / height;
}

// 体を守る楕円（画面の UV と、画面の高さを 1 とした半径）。
struct SpeedFxGuard {
    float u = 0.0f;
    float v = 0.0f;
    float radius = 0.0f;
    bool enabled = false;
};

// 速度感の Action Post をこのフレームの分として送る。出していなかった所から出し始めたら数える（エンジンは効果の準備を
// し直す。確かめ用）。
void SendSpeedFx(HIKARI::WorldView& world, CloudMount& mount, float amount, const SpeedFxGuard& guard, bool wasAccepted,
                 const HIKARI::FrameContext& frame) {
    HIKARI::GameProjectActionPostFrameRequest request{};
    request.sourceId = kSpeedFxSource;
    request.priority = kSpeedFxPriority;
    request.values[kSpeedFxFrameSlot] = {amount, mount.speedFxCenterU, mount.speedFxCenterV, 0.0f};
    request.channelMasks[kSpeedFxFrameSlot] = kSpeedFxFrameMask;
    request.values[kSpeedFxGuardSlot] = {guard.u, guard.v, guard.radius, guard.enabled ? 1.0f : 0.0f};
    request.channelMasks[kSpeedFxGuardSlot] = kSpeedFxGuardMask;
    mount.speedFxAccepted =
        world.GetPresentationVfx().SubmitActionPostProfile(std::string_view(mount.speedFxProfile.guid), request);
    if (mount.speedFxAccepted)
        ++mount.speedFxSubmits;
    if (!mount.speedFxAccepted || wasAccepted)
        return;
    ++mount.speedFxStarts;
    if (mount.traceEveryFrames > 0)
        GameLog::InfoBounded<96>("CloudMount", "SpeedFxStart frame=%llu starts=%llu",
                                 static_cast<unsigned long long>(frame.frameIndex),
                                 static_cast<unsigned long long>(mount.speedFxStarts));
}

// 速度感の全画面の効果：強さと流れの中心・体を守る楕円を決め、強さが 0 でなければこのフレームの Action Post として
// 送る（送らないフレームは効果が無い）。降りた後も弱まり終えるまで送る。
void SubmitSpeedFx(HIKARI::WorldView& world, HIKARI::ObjectView object, CloudMount& mount, const Player& player,
                   const HIKARI::FrameContext& frame) {
    const float dt = std::max(0.0f, frame.unscaledDt);
    const float target = CloudMountSpeedFx::TargetStrength(mount);
    const float strength = CloudMountSpeedFx::StepStrength(mount, dt);
    const bool wasAccepted = mount.speedFxAccepted;
    mount.speedFxAccepted = false;
    if (strength <= 0.0f && mount.state == CloudMountState::None) {
        // 次に乗った時は、最初の進む向きへ中心を一度に置く。
        mount.speedFxHasCenter = false;
        mount.speedFxFacing = 1.0f;
        return;
    }
    HIKARI::GameProjectCameraViewSnapshot snapshot{};
    CloudMountSpeedFxView view{};
    const bool hasView = ReadSpeedFxView(world, snapshot, view);
    float headingU = -1.0f;
    float headingV = -1.0f;
    const float speed = VectorMath::Length(mount.velocity);
    const Vec3 heading = speed > 0.0f ? VectorMath::Scale(mount.velocity, 1.0f / speed) : Vec3{};
    if (hasView && speed > kSpeedFxMinimumHeadingSpeed) {
        mount.speedFxFacing = CloudMountSpeedFx::HeadingOnScreen(mount, view, heading, headingU, headingV);
        CloudMountSpeedFx::StepCenter(mount, headingU, headingV, !mount.speedFxHasCenter, dt);
        mount.speedFxHasCenter = true;
    }
    HIKARI::GameProjectTransform transform{};
    object.GetWorldTransform(transform);
    transform.position = PlayerRules::PresentedPosition(player, transform.position, frame.fixedInterpolationAlpha);
    const Vec3 guardCenter{transform.position.x, transform.position.y - mount.speedFxGuardDrop, transform.position.z};
    SpeedFxGuard guard;
    guard.enabled =
        hasView && mount.speedFxGuardRadius > 0.0f &&
        CloudMountSpeedFx::SphereOnScreen(view, guardCenter, mount.speedFxGuardRadius, guard.u, guard.v, guard.radius);
    const float facing = mount.speedFxFacing;
    const float amount = strength * facing;
    if (amount > 0.0f && mount.speedFxHasCenter && mount.speedFxProfile.IsSet())
        SendSpeedFx(world, mount, amount, guard, wasAccepted, frame);
    if (mount.traceEveryFrames <= 0 || (target <= 0.0f && strength <= 0.0f))
        return;
    float probeHeadingU = -1.0f;
    float probeHeadingV = -1.0f;
    float probeGuardU = -1.0f;
    float probeGuardV = -1.0f;
    if (hasView) {
        ProbeOnScreen(snapshot, VectorMath::Add(view.eye, VectorMath::Scale(heading, kSpeedFxProbeDistance)),
                      probeHeadingU, probeHeadingV);
        ProbeOnScreen(snapshot, guardCenter, probeGuardU, probeGuardV);
    }
    GameLog::InfoBounded<512>(
        "CloudMount",
        "SpeedFx frame=%llu speed=%.3f boost=%d dive=%.3f target=%.4f strength=%.4f facing=%.3f "
        "amount=%.4f heading=(%.4f,%.4f) center=(%.4f,%.4f) guard=(%.4f,%.4f,%.4f,%d) "
        "probeHeading=(%.4f,%.4f) probeGuard=(%.4f,%.4f) view=%d accepted=%d submits=%llu rawDtMs=%.2f",
        static_cast<unsigned long long>(frame.frameIndex), static_cast<double>(mount.flight.speed),
        static_cast<int>(mount.flight.boosting), static_cast<double>(mount.flight.dive), static_cast<double>(target),
        static_cast<double>(strength), static_cast<double>(facing), static_cast<double>(amount),
        static_cast<double>(headingU), static_cast<double>(headingV), static_cast<double>(mount.speedFxCenterU),
        static_cast<double>(mount.speedFxCenterV), static_cast<double>(guard.u), static_cast<double>(guard.v),
        static_cast<double>(guard.radius), static_cast<int>(guard.enabled), static_cast<double>(probeHeadingU),
        static_cast<double>(probeHeadingV), static_cast<double>(probeGuardU), static_cast<double>(probeGuardV),
        static_cast<int>(hasView), static_cast<int>(mount.speedFxAccepted),
        static_cast<unsigned long long>(mount.speedFxSubmits), static_cast<double>(frame.rawDt * 1000.0f));
}

} // namespace

void CloudMountSystem::Update(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!IsPlaying(frame))
        return;
    const auto input = world.GetInput();
    ForEachRider([&](HIKARI::ObjectView, CloudMount& mount, Player& player) {
        // 演出の間（ボスの登場・フェーズの演出）は乗れず、飛ぶ入力も読まない。演出が開けるまで使わない場面も乗れない。
        const bool held = PlayerRules::IsCinematicHeld(player);
        if (ReadAction(input, "Gameplay.Mount").pressed && !held && CloudMountRules::IsUsable(mount) &&
            !mount.scriptWaiting)
            mount.mountPressed = true;
        const auto move = ReadAction(input, "Gameplay.Move");
        mount.input.strafe = std::isfinite(move.x) ? move.x : 0.0f;
        mount.input.forward = std::isfinite(move.y) ? move.y : 0.0f;
        mount.input.ascend = ReadAction(input, "Gameplay.Jump").down != 0u;
        mount.input.descend = ReadAction(input, "Gameplay.Descend").down != 0u;
        mount.input.boost = ReadAction(input, "Gameplay.Sprint").down != 0u;
        if (held)
            mount.input = {};
        // 騎乗中のカメラ：上下の遊びを無くして素早く追い、見上げ・見下ろしを広げ、速さで引く・画角・傾きなどの見せ方を
        // 要求する。同じフレームの LateUpdate（PlayerCamera）が使う。降りると要求をやめ、PlayerCamera が普段へ戻す。
        if (CloudMountRules::IsMounted(mount) && !mount.scriptWaiting) {
            PlayerRules::RequestCamera(player, CloudMountCamera::BuildRequest(mount, std::max(0.0f, frame.unscaledDt)));
        } else {
            CloudMountCamera::Reset(mount);
            // 降りた後の落下は、地面に着くまで上下を素早く追う（体が画面の下へ外れないように）。
            if (mount.fallingFromMount)
                PlayerRules::RequestCamera(player, CloudMountCamera::BuildFallRequest(mount));
        }
    });
}

void CloudMountSystem::PreFixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!IsPlaying(frame) || frame.fixedDt <= 0.0f)
        return;
    ForEachRider([&](HIKARI::ObjectView object, CloudMount& mount, Player& player) {
        StepState(world, object, mount, player, frame.fixedTickIndex);
    });
}

void CloudMountSystem::FixedUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!IsPlaying(frame) || frame.fixedDt <= 0.0f)
        return;
    ForEachRider([&](HIKARI::ObjectView object, CloudMount& mount, Player& player) {
        StepFlight(world, object, mount, player, frame);
    });
}

void CloudMountSystem::LateUpdate(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!IsPlaying(frame))
        return;
    ForEachRider([&](HIKARI::ObjectView object, CloudMount& mount, Player& player) {
        CloudMountVisuals::Update(world, object, mount, player, frame);
        SubmitCameraEffects(world, mount, player, frame);
        SubmitSpeedFx(world, object, mount, player, frame);
    });
}

bool CloudMountSystem::ScriptSummon(HIKARI::WorldView& world, HIKARI::GameProjectObjectHandle playerObject,
                                    float flySeconds, bool pour, uint64_t tick, const CloudScriptPath* path) {
    const HIKARI::ObjectView object = world.FindObject(playerObject);
    CloudMount* mount = object.IsValid() ? ComponentLookup::GameOnObject<CloudMount>(object) : nullptr;
    if (mount == nullptr || ComponentLookup::GameOnObject<Player>(object) == nullptr)
        return false;
    // もう呼んである・乗っている時は何もしない。
    if (mount->state != CloudMountState::None)
        return true;
    HIKARI::GameProjectTransform transform{};
    object.GetWorldTransform(transform);
    CloudMountRules::BeginScriptedSummon(*mount, transform.position.y, flySeconds, pour, path);
    char extra[64]{};
    std::snprintf(extra, sizeof(extra), "fly=%.3f pour=%d", static_cast<double>(flySeconds), static_cast<int>(pour));
    Log(object, *mount, "ScriptSummon", tick, extra);
    return true;
}

CloudScriptResult CloudMountSystem::ScriptMount(HIKARI::WorldView& world, HIKARI::GameProjectObjectHandle playerObject,
                                                float lift, float liftSeconds, uint64_t tick) {
    const HIKARI::ObjectView object = world.FindObject(playerObject);
    CloudMount* mount = object.IsValid() ? ComponentLookup::GameOnObject<CloudMount>(object) : nullptr;
    Player* player = object.IsValid() ? ComponentLookup::GameOnObject<Player>(object) : nullptr;
    if (mount == nullptr || player == nullptr)
        return CloudScriptResult::Missing;
    if (mount->state == CloudMountState::Riding && PlayerRules::IsRiding(*player))
        return CloudScriptResult::Done;
    // 演出の止めの間も乗せられる（乗れるのは、プレイヤーが通常の状態で動作の最中でない時）。
    if (!PlayerRules::IsRiding(*player) && !PlayerRules::BeginRide(*player)) {
        char extra[64]{};
        std::snprintf(extra, sizeof(extra), "playerState=%d", static_cast<int>(PlayerRules::GetState(*player)));
        Log(object, *mount, "ScriptMountWait", tick, extra);
        return CloudScriptResult::Retry;
    }
    HIKARI::GameProjectTransform transform{};
    object.GetWorldTransform(transform);
    const int frames = static_cast<int>(std::lround(std::max(0.0f, liftSeconds) * FixedTick::kPerSecond));
    CloudMountRules::BeginScriptedRide(*mount, transform.position.y, lift, frames);
    char extra[96]{};
    std::snprintf(extra, sizeof(extra), "lift=%.3f liftFrames=%d", static_cast<double>(lift), mount->scriptLiftFrames);
    Log(object, *mount, "ScriptMount", tick, extra);
    return CloudScriptResult::Done;
}

bool CloudMountSystem::ScriptDismount(HIKARI::WorldView& world, HIKARI::GameProjectObjectHandle playerObject,
                                      const char* why, uint64_t tick) {
    const HIKARI::ObjectView object = world.FindObject(playerObject);
    CloudMount* mount = object.IsValid() ? ComponentLookup::GameOnObject<CloudMount>(object) : nullptr;
    if (mount == nullptr || (mount->state != CloudMountState::Riding && mount->state != CloudMountState::Summoning))
        return false;
    CloudMountRules::Enter(*mount, CloudMountState::Dismissing);
    char extra[96]{};
    std::snprintf(extra, sizeof(extra), "why=%s", why != nullptr ? why : "");
    Log(object, *mount, "ScriptDismiss", tick, extra);
    return true;
}

} // namespace Project_TD2_2
