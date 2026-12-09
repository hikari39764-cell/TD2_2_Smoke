#include "PlayerLook.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

#include "HIKARI/Project/ActionViews.h"
#include "../Common/ComponentLookup.h"
#include "../Common/FixedTick.h"
#include "../Common/GameLog.h"
#include "../Common/PlayerMotion.h"
#include "../Common/VectorMath.h"
#include "../Gourd/GourdComponent.h"
#include "../Gourd/GourdShotComponent.h"
#include "../Gourd/GourdShotRules.h"
#include "../Gourd/GourdSystem.h"
#include "Player.h"
#include "PlayerLookCinematic.h"
#include "PlayerRules.h"

namespace Project_TD2_2 {

namespace {

using Vec3 = HIKARI::GameProjectFloat3;
using Quat = HIKARI::GameProjectQuaternion;
using VectorMath::Conjugate;
using VectorMath::kRadiansPerDegree;
using VectorMath::kTau;
using VectorMath::Multiply;
using VectorMath::Rotate;

// ばねを解く刻みの上限 (秒)。フレームが長い時は刻んで解く（長い刻みで解くと発散する）。
constexpr float kSpringStep = 1.0f / 120.0f;
// クリップの速さをこれより小さく変える時は送らない（毎フレーム送らない）。
constexpr float kRateEpsilon = 0.02f;
// 加速の上限 (m/s²)。瞬間移動のような飛びで、傾きが振り切れないように。
constexpr float kMaxAccel = 40.0f;
// 走りの帯を出てから、この秒のうちに止まったら「走りから止まった」とみなす（帯が走り → 歩きと先に落ちていても、
// 止まる動きを出す）。
constexpr float kStopWindowSeconds = 0.25f;
// 吹っ飛びの初めの tick は地面から跳ね上がる前なので、この F より後に地面に着いていたら着地したとみなす。
constexpr int kKnockLiftFrames = 2;
// 規則の止まる滑りが始まった時、前のクリップの混ぜが途中でも、この F まで待っても終わらなければ止まるクリップへ替える。
constexpr int kSlideStartGraceFrames = 3;
// 規則の滑りが、止まるクリップの根の動きの終わりよりこの秒以上早く終わったら、打ち切られた（撃つなど）とみなす。
constexpr float kSlideEndSlackSeconds = 0.1f;
// 上半身の重ねが同じクリップのまま、1 フレームでこれより進みが跳んだら（連射をやめた・振り直しの初めへ戻るなど）、
// 前の姿から寄せる（ふつうの進みは前隙の速い所でも 1 フレーム 0.08 ほど）。
constexpr float kLayerJumpTime = 0.12f;
// 地上で吸う間の手応え：吸えている速さ・斬撃を引き込む度合いをならす長さ（秒）、噛んだ・呑み込んだ時に弾くばねの
// 収まり（1 未満。少し揺れ返す）、弾きを胸（leanUpperNode）が受け持つ割合（残りは腰の上）。
constexpr float kAbsorbPullSeconds = 0.15f;
constexpr float kAbsorbKickDamping = 0.45f;
constexpr float kAbsorbKickUpperShare = 0.65f;

constexpr Quat kIdentity{0.0f, 0.0f, 0.0f, 1.0f};

// 上半身の重ねを替える時に、前の姿から寄せる骨（kCatchNames の 1 番から）と、その親（kCatchParents。kCatchNames の
// 番号。0 の腰は下の体の骨で、重ねでは替わらない）。指は入れない（小さいので替えた時のまま）。
constexpr std::array<std::string_view, 14> kCatchNames = {
    "Hips",    "Spine",       "Spine1",   "Spine2",        "Neck",     "Head",         "LeftShoulder",
    "LeftArm", "LeftForeArm", "LeftHand", "RightShoulder", "RightArm", "RightForeArm", "RightHand"};
constexpr std::array<int, 14> kCatchParents = {-1, 0, 1, 2, 3, 4, 3, 6, 7, 8, 3, 10, 11, 12};
static_assert(std::tuple_size<decltype(PlayerLook::catchRotation)>::value + 1 == kCatchNames.size());
// SampleSocketTransformsAtTime が 1 回に取り出せる付け所の数。
constexpr size_t kSampleBatch = 8;

// 状態に合わせて、速さの帯の代わりに流す動き。
enum LookPose : int { kPoseNone = 0, kPoseDodge, kPoseStagger, kPoseFly, kPoseDown, kPoseGetUp, kPoseDead };

Quat AxisAngle(Vec3 axis, float degrees) {
    const float half = degrees * kRadiansPerDegree * 0.5f;
    const float s = std::sin(half);
    return {axis.x * s, axis.y * s, axis.z * s, std::cos(half)};
}

Quat PitchRoll(float pitch, float roll) {
    // 前へ倒す（+X まわり）と、左右へ倒す（+Z まわり）。
    return Multiply(AxisAngle({1.0f, 0.0f, 0.0f}, pitch), AxisAngle({0.0f, 0.0f, 1.0f}, roll));
}

void StepSpring(PlayerLookSpring& spring, float target, float hz, float damping, float dt) {
    const float w = kTau * hz;
    for (float left = dt; left > 0.0f; left -= kSpringStep) {
        const float h = std::min(left, kSpringStep);
        spring.velocity += (w * w * (target - spring.angle) - 2.0f * damping * w * spring.velocity) * h;
        spring.angle += spring.velocity * h;
    }
}

Vec3 Follow(Vec3 now, Vec3 target, float seconds, float dt) {
    if (seconds <= 0.0f)
        return target;
    return {VectorMath::Approach(now.x, target.x, seconds, dt), VectorMath::Approach(now.y, target.y, seconds, dt),
            VectorMath::Approach(now.z, target.z, seconds, dt)};
}

float Smooth(float t) {
    t = VectorMath::Clamp01(t);
    return t * t * (3.0f - 2.0f * t);
}

float Lerp(float a, float b, float t) { return a + (b - a) * t; }

// 骨の今の向き（模型の空間）で、模型の空間の回転 rotation を、その骨の節点の局所の足し分へ直して渡す。渡した足し分を
// 返す（骨が読めない時は回さない）。
Quat ApplyModelRotation(const HIKARI::AnimationView& animation, uint64_t handle, std::string_view node, Quat rotation) {
    HIKARI::GameProjectTransform pose{};
    if (!animation.GetSocketTransform(handle, node, HIKARI::GameProjectAnimationSocketSpace::Local, pose))
        return kIdentity;
    HIKARI::GameProjectTransform offset{};
    offset.rotation = Multiply(Multiply(Conjugate(pose.rotation), rotation), pose.rotation);
    (void)animation.SetNodeLocalTransformOffset(handle, node, offset);
    return offset.rotation;
}

Quat NormalizeQuat(Quat q) {
    const float length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (length < 1e-6f)
        return kIdentity;
    return {q.x / length, q.y / length, q.z / length, q.w / length};
}

// 角度（度）を -180〜180 へ。
float WrapDegrees(float degrees) {
    degrees = std::fmod(degrees + 180.0f, 360.0f);
    if (degrees < 0.0f)
        degrees += 360.0f;
    return degrees - 180.0f;
}

// 向きの回転の、水平の向き（度。+Z が 0、左回りが正）。
float YawOf(Quat rotation) {
    const Vec3 forward = Rotate(rotation, Vec3{0.0f, 0.0f, 1.0f});
    return std::atan2(forward.x, forward.z) / kRadiansPerDegree;
}

void ResetMotion(PlayerLook& look) {
    look.velocity = look.lastVelocity = look.accel = {};
    look.rawSpeed = 0.0f;
    look.lean = look.bank = {};
}

bool PlayClip(const HIKARI::AnimationView& animation, uint64_t handle, PlayerLook& look, const std::string& clip,
              float blendSeconds, bool loop) {
    if (clip.empty())
        return false;
    if (!animation.CrossFade(handle, clip, blendSeconds, loop ? 1u : 0u, 1u)) {
        if (look.failedClip != clip) {
            look.failedClip = clip;
            GameLog::WarnBounded<256>("PlayerLook",
                                      "[PlayerLook] クリップ「%s」を流せません（模型にその名前のクリップが無い）",
                                      clip.c_str());
        }
        return false;
    }
    look.playing = clip;
    look.playRate = -1.0f; // 次に速さを必ず送る
    return true;
}

// 前のクリップの混ぜが、次のクリップへ替えてよい所まで進んだか。混ぜの途中で次の混ぜを始めると、エンジンは混ぜ元を
// 捨てて今の混ぜ先だけから混ぜ直すので、姿が 1 フレームで跳ぶ。
bool BlendSettled(const HIKARI::AnimationView& animation, uint64_t handle, const PlayerLook& look) {
    HIKARI::GameProjectAnimationState state{};
    if (!animation.GetState(handle, state))
        return true;
    return state.transitioning == 0u || state.transitionWeight >= look.blendReadyWeight;
}

// 位置の補間が終わった描画姿勢から速度と加速度を測る。
void TrackMotion(PlayerLook& look, Vec3 position, float dt) {
    if (look.hasLast && dt > 0.0f) {
        const Vec3 moved = VectorMath::Difference(position, look.lastPosition);
        if (VectorMath::Length(moved) > look.teleportDistance) {
            ResetMotion(look);
        } else {
            const Vec3 raw{moved.x / dt, 0.0f, moved.z / dt};
            look.rawSpeed = std::sqrt(raw.x * raw.x + raw.z * raw.z);
            look.velocity = Follow(look.velocity, raw, look.speedSmoothSeconds, dt);
            Vec3 accel = VectorMath::Scale(VectorMath::Difference(look.velocity, look.lastVelocity), 1.0f / dt);
            const float length = VectorMath::Length(accel);
            if (length > kMaxAccel)
                accel = VectorMath::Scale(accel, kMaxAccel / length);
            look.accel = Follow(look.accel, accel, look.accelSmoothSeconds, dt);
        }
    }
    look.hasLast = true;
    look.lastPosition = position;
    look.lastVelocity = look.velocity;
}

// 地上で吸う間の脚（c-50970a）：脚の向きを世界に残し（腰のひねり look.twist ＝ 脚の向き − 模型の向き。上半身は
// ApplySway が背骨 3 本で模型の向きへ戻す）、差が absorbStepStartDegrees を超えるか歩いたら踏み替え（look.stepping。
// StepClips が足踏みのクリップにする）、absorbStepTurnSpeed で模型の向きへ追う。modelYaw は描いている模型の向き
// （体の向きと、向きの跳びで模型を残している角度。度。左が正）。
void StepAbsorbLegs(PlayerLook& look, float modelYaw, float speed, bool pushing, float dt) {
    if (!look.stanceLegs) {
        look.stanceLegs = true;
        look.legYaw = WrapDegrees(modelYaw + look.twist);
        look.stepping = false;
        look.stepTime = 0.0f;
    }
    look.backward = false;
    float twist = WrapDegrees(look.legYaw - modelYaw);
    const bool moving = pushing && speed > look.absorbStepMoveSpeed;
    if (!look.stepping && (moving || std::fabs(twist) > look.absorbStepStartDegrees)) {
        look.stepping = true;
        look.stepTime = 0.0f;
    }
    if (look.stepping) {
        look.stepTime += dt;
        const float turn = look.absorbStepTurnSpeed * dt;
        twist = twist > 0.0f ? std::max(0.0f, twist - turn) : std::min(0.0f, twist + turn);
        if (!moving && std::fabs(twist) <= look.absorbStepEndDegrees && look.stepTime >= look.absorbStepMinSeconds)
            look.stepping = false;
    }
    twist = std::clamp(twist, -look.absorbTwistMax, look.absorbTwistMax);
    look.legYaw = WrapDegrees(modelYaw + twist);
    look.twist = twist;
}

// 減衰のあるばねを、止まった所から速さ v で弾いた時の、いちばん振れた角度が peak になる v（度/秒）。
float KickVelocity(float peak, float hz) {
    const float w = kTau * hz;
    const float z = kAbsorbKickDamping;
    const float d = std::sqrt(1.0f - z * z);
    return peak * w / std::exp(-z / d * std::atan2(d, z));
}

// 吸う力の手応え（c-50970a）：吸えている速さで胸を前へ引かれ、腰の上で後ろへ堪え、細かく震える。斬撃を引き込む間は
// 強く。噛んだ時は胸を前へ、呑み込んだ時は後ろへ弾く（ばね。吸うのをやめても収まるまで残る）。ApplySway が
// このフレームの傾きに足す。
void StepAbsorbReaction(PlayerLook& look, const Gourd* gourd, bool absorbing, float dt) {
    float intake = 0.0f;
    float slash = 0.0f;
    if (gourd != nullptr) {
        if (absorbing) {
            intake = VectorMath::Clamp01(gourd->intakeRate / std::max(0.1f, gourd->absorbFullIntake));
            slash = VectorMath::Clamp01(gourd->pullBlend);
        }
        if (!look.absorbSeen) {
            look.absorbSeen = true;
            look.biteSeen = gourd->biteCount;
            look.gulpSeen = gourd->catchCount;
        }
        if (gourd->biteCount > look.biteSeen)
            look.absorbKick.velocity += KickVelocity(look.absorbBiteKick, look.absorbKickHz);
        if (gourd->catchCount > look.gulpSeen)
            look.absorbKick.velocity -= KickVelocity(look.absorbGulpKick, look.absorbKickHz);
        look.biteSeen = gourd->biteCount;
        look.gulpSeen = gourd->catchCount;
    }
    look.absorbPull = VectorMath::Approach(look.absorbPull, intake, kAbsorbPullSeconds, dt);
    look.absorbSlash = VectorMath::Approach(look.absorbSlash, slash, kAbsorbPullSeconds, dt);
    StepSpring(look.absorbKick, 0.0f, look.absorbKickHz, kAbsorbKickDamping, dt);
    // 震えの時計は吸う間だけ進める（大きくなりすぎないよう、震えの周期の倍で回す）。
    const float period = 100.0f / std::max(1.0f, look.absorbShakeHz);
    look.shakeClock = absorbing ? std::fmod(look.shakeClock + dt, period) : 0.0f;
    const float shake = look.absorbShakeDegrees * look.absorbPull + look.absorbSlashShake * look.absorbSlash;
    const float w = kTau * look.absorbShakeHz * look.shakeClock;
    const float kick = look.absorbKick.angle;
    look.absorbUpperPitch = look.absorbPullForward * look.absorbPull + look.absorbSlashPull * look.absorbSlash +
                            kick * kAbsorbKickUpperShare +
                            shake * (0.6f * std::sin(w) + 0.4f * std::sin(1.73f * w + 1.3f));
    look.absorbLowerPitch =
        -look.absorbStrainBack * (look.absorbPull + look.absorbSlash) + kick * (1.0f - kAbsorbKickUpperShare);
    look.absorbUpperRoll = shake * 0.7f * (0.6f * std::sin(1.19f * w + 2.1f) + 0.4f * std::sin(2.31f * w + 0.4f));
}

// ロックオン中の足運び：走る入力なしでロックオンし、歩き・走りの帯で進んでいる間は、体の向き（bodyRotation）から
// 移動の入力の向きへの角度で、腰のひねり（twist）と後ろ歩きにするか（backward）を決める（測った速さの向きは、
// のけぞりの押し戻しなどが混ざって動き出しに揺れるので使わない。入力を離して止まりかけの間は前のまま）。
// 回復の間（ゆっくり歩ける）も後ろ歩きにするかは決めるが、腰はひねらない（回復の重ねは上半身の向きをクリップのまま
// 保つ入れ方なので、背骨で戻すと上半身がずれるおそれがある）。ほかの時はひねりを戻す（回避・食らった動きの間はすぐ 0）。
// 地上で吸う間（stance）は StepAbsorbLegs が脚を決める。
void StepStride(PlayerLook& look, const Player& player, Quat bodyRotation, bool riding, float speed, bool stance,
                float modelYaw, float dt) {
    const bool pushingNow = std::hypot(player.moveInput.x, player.moveInput.z) > PlayerMotion::kMoveInputDeadZone;
    if (stance) {
        StepAbsorbLegs(look, modelYaw, speed, pushingNow, dt);
        return;
    }
    look.stanceLegs = false;
    look.stepping = false;
    const PlayerState state = PlayerRules::GetState(player);
    const bool healing = state == PlayerState::Heal;
    const bool active = player.lockedOn && !player.sprinting && !riding && (state == PlayerState::Normal || healing) &&
                        look.pose == kPoseNone && speed > std::max(0.0f, look.moveStartSpeed - look.switchMargin);
    const bool pushing = pushingNow;
    float target = look.twist;
    if (active && pushing) {
        const Vec3 local = Rotate(Conjugate(bodyRotation), player.moveInput);
        const float angle = std::atan2(local.x, local.z) / kRadiansPerDegree; // 左が正
        const float open = std::fabs(angle);
        if (look.backward ? open < look.strideBackAngle - look.strideBackMargin : open > look.strideBackAngle)
            look.backward = !look.backward;
        const float leg = look.backward ? angle - std::copysign(180.0f, angle) : angle;
        target = healing ? 0.0f : std::clamp(leg, -look.strideTwistMax, look.strideTwistMax);
    } else if (!active) {
        look.backward = false;
        target = 0.0f;
    }
    look.twist = look.pose != kPoseNone ? 0.0f : VectorMath::Approach(look.twist, target, look.strideTwistSeconds, dt);
}

// 走りから止まる：しばらく走ってから止まった時に、踏ん張って止まるクリップを一度流し、終わりの手前で待機へ混ぜる。
// 規則が滑る時（Player.stopSlideDistance が 0 より大きい）は、規則の滑りが始まった時に流し、滑りの長さ
// （stopSlideFrames）でクリップの根の動き（stopClipRootSeconds まで）が終わる速さで流す（体の進みと足がそろう）。
// 入力が戻る・乗る・滑りが途中で打ち切られた（撃つなど）時はやめる。
// 規則が滑らない時は前のまま：止まったかを、ならす前の速さ（rawSpeed）で見る（ならした速さは落ちるのが遅く、帯が走り →
// 歩き → 待機と落ちる間に歩きのクリップが挟まるため）。始めるのは移動の入力を離した時だけ（pushing の間は、壁やボスの体
// に当たって止まっても踏ん張らない）。前のクリップの混ぜがまだ途中（settled が false）の間は始めない。止まる途中で
// 動き出す・乗るとやめる。流している間は true（帯のクリップへ替えない）。
bool StepStop(const HIKARI::AnimationView& animation, uint64_t handle, PlayerLook& look, const Player& player, int band,
              bool riding, bool pushing, bool settled, float dt) {
    if (band == 2) {
        look.runHeld += dt;
        look.sinceRun = 0.0f;
    } else {
        look.sinceRun += dt;
        if (look.sinceRun > kStopWindowSeconds)
            look.runHeld = 0.0f;
    }
    const bool slideRule = player.stopSlideDistance > 0.0f;
    const bool sliding = player.stopSlideFrame >= 0;
    if (!sliding)
        look.slideSeen = false;
    const float moveStop = std::max(0.0f, look.moveStartSpeed - look.switchMargin);
    if (look.stopLeft > 0.0f) {
        const float rootLeft = std::max(0.0f, look.stopClipSeconds - look.stopClipRootSeconds);
        const bool cut = look.stopFromSlide
                             ? pushing || (!sliding && look.stopLeft > rootLeft + kSlideEndSlackSeconds * look.stopRate)
                             : look.rawSpeed > look.moveStartSpeed;
        if (riding || cut) {
            look.stopLeft = 0.0f; // 動き出した：帯のクリップへ混ぜる
            look.stopFromSlide = false;
            return false;
        }
        look.stopLeft -= dt * look.stopRate;
        if (look.stopLeft > look.stopExitSeconds)
            return true;
        look.stopLeft = 0.0f;
        look.stopFromSlide = false;
        if (PlayClip(animation, handle, look, look.idleClip, std::max(look.blendSeconds, look.stopExitSeconds), true))
            look.band = 0;
        return true;
    }
    const bool stopOk = !look.stopClip.empty() && look.failedClip != look.stopClip;
    if (slideRule) {
        if (!sliding || look.slideSeen || riding || !stopOk ||
            (!settled && player.stopSlideFrame < kSlideStartGraceFrames))
            return false;
        look.slideSeen = true;
        if (!PlayClip(animation, handle, look, look.stopClip, look.stopBlendSeconds, false))
            return false;
        const float slideSeconds = FixedTick::Seconds(std::max(1, player.stopSlideFrames));
        look.stopRate = std::clamp(look.stopClipRootSeconds / slideSeconds, 0.05f, 10.0f);
        look.stopFromSlide = true;
    } else {
        if (riding || pushing || look.backward || look.rawSpeed >= moveStop || (look.band != 1 && look.band != 2) ||
            !stopOk || !settled || look.runHeld < look.stopMinRunSeconds || look.sinceRun > kStopWindowSeconds)
            return false;
        if (!PlayClip(animation, handle, look, look.stopClip, look.stopBlendSeconds, false))
            return false;
        look.stopRate = look.motionSpeed;
        look.stopFromSlide = false;
    }
    look.band = 0;
    look.runHeld = 0.0f;
    look.stopLeft = look.stopClipSeconds;
    return true;
}

// いまの状態で流したい動き。吹っ飛びは、宙にいる間は宙の形、地面に着いたら（地面を滑る吹っ飛びは初めから）
// 手を突く動きにし、一度手を突いたら宙へ戻さない。
LookPose WantedPose(const PlayerLook& look, const Player& player, bool grounded) {
    switch (player.state) {
    case PlayerState::Roll: return kPoseDodge;
    case PlayerState::Stagger: return kPoseStagger;
    case PlayerState::Knockback:
        if (look.pose == kPoseDown || PlayerKnockback::Height(player) <= 0.0f ||
            (grounded && player.stateFrame >= kKnockLiftFrames))
            return kPoseDown;
        return kPoseFly;
    case PlayerState::Down: return kPoseDown;
    case PlayerState::GetUp: return kPoseGetUp;
    case PlayerState::Dead: return kPoseDead;
    default: return kPoseNone;
    }
}

const std::string& PoseClip(const PlayerLook& look, LookPose pose) {
    static const std::string none;
    switch (pose) {
    case kPoseDodge: return look.dodgeClip;
    case kPoseStagger: return look.staggerClip;
    case kPoseFly: return look.flyClip;
    case kPoseDown: return look.downClip;
    case kPoseGetUp: return look.getUpClip;
    case kPoseDead: return look.deadClip;
    default: return none;
    }
}

// 動きの再生の速さ。状態の長さが決まっているもの（回避・のけぞり・手を突く・起き上がり）は、その残りで流し切る
// （全体の「動きの速さ」は掛けない。回避は dodgeRollEndTime まで）。宙と死は全体の「動きの速さ」で流す。
float PoseRate(const PlayerLook& look, const Player& player, LookPose pose) {
    const auto fit = [](float clipSeconds, int frames) {
        return clipSeconds / FixedTick::Seconds(std::max(frames, 1));
    };
    switch (pose) {
    case kPoseDodge:
        return fit(look.dodgeClipSeconds * std::clamp(look.dodgeRollEndTime, 0.1f, 1.0f), player.rollFrames);
    case kPoseStagger: return fit(look.staggerClipSeconds, player.staggerFrames);
    case kPoseDown: {
        // 吹っ飛びの着地からなら、吹っ飛びの残りとダウンの全体。ダウンの途中からなら、ダウンの残り。
        const int left = player.state == PlayerState::Knockback
                             ? std::max(0, PlayerKnockback::Frames(player) - player.stateFrame) + player.downFrames
                             : player.downFrames - player.stateFrame;
        return fit(look.downClipSeconds, left);
    }
    case kPoseGetUp: return fit(look.getUpClipSeconds, player.getUpFrames - player.stateFrame);
    default: return look.motionSpeed;
    }
}

// 状態に合わせた動きへ替える（同じ状態に入り直した時は初めから流し直す）。流せないクリップの動きは出さず、
// 速さの帯のクリップのままにする。回避が終わって通常に戻った時、tail なら（入力が無い）回避のクリップの残り（立ち
// 上がり）を同じ速さで流し続ける（look.dodgeLeft。StepClips が待機へ混ぜる）。
void StepPose(const HIKARI::AnimationView& animation, uint64_t handle, PlayerLook& look, const Player& player,
              bool grounded, bool tail) {
    LookPose pose = WantedPose(look, player, grounded);
    const bool again = pose != kPoseNone && pose == look.pose && player.stateFrame < look.poseFrame;
    look.poseFrame = player.stateFrame;
    if (pose == look.pose && !again)
        return;
    const std::string& clip = PoseClip(look, pose);
    const float blend = pose == kPoseDodge ? look.dodgeBlendSeconds : look.hitBlendSeconds;
    if (pose != kPoseNone &&
        (clip.empty() || look.failedClip == clip || !PlayClip(animation, handle, look, clip, blend, pose == kPoseFly)))
        pose = kPoseNone;
    if (pose == kPoseNone) {
        const float rest = 1.0f - std::clamp(look.dodgeRollEndTime, 0.1f, 1.0f);
        if (look.pose == kPoseDodge && tail && player.state == PlayerState::Normal && rest > 0.0f &&
            look.playing == look.dodgeClip && look.poseRate > 0.0f)
            look.dodgeLeft = look.dodgeClipSeconds * rest / look.poseRate;
        else if (look.pose != kPoseNone)
            look.playing.clear(); // 速さの帯のクリップへ混ぜて戻す
        look.pose = kPoseNone;
        return;
    }
    look.pose = pose;
    look.poseRate = PoseRate(look, player, pose);
    look.dodgeLeft = 0.0f;
    look.stopLeft = 0.0f;
    look.stopFromSlide = false;
    look.runHeld = 0.0f;
}

// 境目でクリップが行き来しないよう、速さの帯には出入りで別々のしきい値を使う。加速・減速の途中で通り過ぎるだけの帯の
// クリップは挟まない（挟むと、混ぜの途中で次の混ぜが始まって姿が跳ぶ）：動き出す時は、入力が目指す速さ（wanted）が
// 走りなら待機から直に走りへ。走りから歩きへ落とすのは、入力が歩きの速さを目指している時だけ（入力を離して止まる
// 途中は走りのまま待機へ）。
// 地上で吸う間（stance）は、帯のクリップの代わりに踏ん張る構え・足踏み（look.stepping の間）を流す。抜けたら帯の
// クリップへ混ぜて戻す。
void StepClips(const HIKARI::AnimationView& animation, uint64_t handle, PlayerLook& look, const Player& player,
               bool grounded, bool riding, float speed, bool stance, float dt) {
    if (!look.started) {
        look.started = PlayClip(animation, handle, look, look.idleClip, 0.0f, true);
        look.band = 0;
    }
    const bool pushing = std::hypot(player.moveInput.x, player.moveInput.z) > PlayerMotion::kMoveInputDeadZone;
    StepPose(animation, handle, look, player, grounded, !pushing && !riding);
    if (look.pose == kPoseNone && stance) {
        look.dodgeLeft = 0.0f;
        look.stopLeft = 0.0f;
        look.stopFromSlide = false;
        look.runHeld = 0.0f;
        const bool stepOk = !look.absorbStepClip.empty() && look.failedClip != look.absorbStepClip;
        const std::string& clip = look.stepping && stepOk ? look.absorbStepClip : look.absorbBraceClip;
        if (clip != look.playing && PlayClip(animation, handle, look, clip, look.absorbStanceBlendSeconds, true))
            look.band = 0;
        look.stanceOn = true;
    } else if (look.stanceOn) {
        look.stanceOn = false;
        if (look.pose == kPoseNone)
            look.playing.clear(); // 帯のクリップへ混ぜて戻す
    }
    if (look.pose == kPoseNone && look.dodgeLeft > 0.0f) {
        // 回避の立ち上がり：動き出す・乗る・ほかの状態になったらやめて帯のクリップへ。流し終わりの手前で待機へ混ぜる。
        if (pushing || riding || player.state != PlayerState::Normal) {
            look.dodgeLeft = 0.0f;
            look.playing.clear();
        } else {
            look.dodgeLeft -= dt;
            if (look.dodgeLeft <= look.dodgeExitSeconds) {
                look.dodgeLeft = 0.0f;
                if (PlayClip(animation, handle, look, look.idleClip, std::max(0.0f, look.dodgeExitSeconds), true))
                    look.band = 0;
            }
        }
    }
    if (look.pose == kPoseNone && look.dodgeLeft <= 0.0f && !look.stanceOn) {
        const float moveStop = std::max(0.0f, look.moveStartSpeed - look.switchMargin);
        const float runStop = std::max(moveStop, look.runStartSpeed - look.switchMargin);
        const float wanted =
            PlayerRules::MoveSpeedLimit(player) * std::min(1.0f, std::hypot(player.moveInput.x, player.moveInput.z));
        const float ahead = std::max(speed, wanted);
        int band = look.band;
        if (riding) {
            band = 3;
        } else if (look.playing.empty()) {
            // 状態に合わせた動き（回避など）が終わった：入力が目指す速さの帯へ（終わってすぐ動き出す時に待機を挟まず、
            // 入力が無ければ、動きの終わりの滑りが測った速さに残っていても待機へ）。
            band = wanted > look.runStartSpeed ? 2 : (wanted > look.moveStartSpeed ? 1 : 0);
        } else if (band == 3) {
            // 降りた：その時の速さと、入力が目指す速さの大きい方の帯へ。
            band = ahead > look.runStartSpeed ? 2 : (ahead > look.moveStartSpeed ? 1 : 0);
        } else if (band == 0 && pushing && speed > look.moveStartSpeed) {
            // 待機から歩き・走りへは、移動の入力がある時だけ（撃った反動・押されるなど、入力なしで動かされる間は
            // 待機の足のまま。歩きを流すと、後ろへ押されながら前へ歩いて見える）。
            band = ahead > look.runStartSpeed ? 2 : 1;
        } else if (band == 1) {
            band = speed < moveStop ? 0 : (speed > look.runStartSpeed ? 2 : 1);
        } else if (band == 2) {
            const bool walking = wanted > look.moveStartSpeed && wanted <= look.runStartSpeed;
            band = speed < moveStop ? 0 : (speed < runStop && walking ? 1 : 2);
        }
        // 乗る構えのクリップが模型に無い時は、待機で乗る（流せなかったクリップは毎フレーム試し直さない）。
        const bool rideOk = !look.rideClip.empty() && look.failedClip != look.rideClip;
        // 後ろ歩きのクリップが模型に無い時は、前へのクリップのまま。
        const std::string& runClip = look.backward && !look.runBackClip.empty() && look.failedClip != look.runBackClip
                                         ? look.runBackClip
                                         : look.runClip;
        const std::string& moveClip =
            look.backward && !look.walkBackClip.empty() && look.failedClip != look.walkBackClip ? look.walkBackClip
                                                                                                : look.moveClip;
        const std::string& clip = band == 3 ? (rideOk ? look.rideClip : look.idleClip)
                                            : (band == 2 ? runClip : (band == 1 ? moveClip : look.idleClip));
        // 前の混ぜがほぼ終わるまでは、帯のクリップを替えない（その間は前の帯のまま流す）。
        const bool settled = BlendSettled(animation, handle, look);
        if (!StepStop(animation, handle, look, player, band, riding, pushing, settled, dt) && clip != look.playing &&
            settled && PlayClip(animation, handle, look, clip, look.blendSeconds, true))
            look.band = band;
    }
    float rate = 1.0f;
    // 歩き・走りのクリップの 1 倍の速さは、1 倍の模型で測った値。模型を大きくした分だけ歩幅が伸びる。
    const float scale = std::clamp(look.bodyScale, 0.05f, 10.0f);
    if (look.pose != kPoseNone || look.dodgeLeft > 0.0f) {
        rate = look.poseRate; // 状態に合わせた動き（回避などは状態の長さに合わせたまま。回避の立ち上がりも同じ速さ）
    } else if (look.stopLeft > 0.0f) {
        rate = look.stopRate; // 走りから止まる（規則の滑りに合わせた速さ）
    } else {
        if (look.band == 1)
            rate = speed / std::max(look.moveClipSpeed * scale, 0.01f);
        else if (look.band == 2)
            rate = speed / std::max(look.runClipSpeed * scale, 0.01f);
        if (look.band != 0)
            rate = std::clamp(rate, look.playRateMin, look.playRateMax);
        rate *= look.motionSpeed; // 全体の「動きの速さ」
    }
    if (std::fabs(rate - look.playRate) > kRateEpsilon && animation.SetSpeed(handle, rate))
        look.playRate = rate;
}

// forward・left は体の向きの加速（m/s²。傾きの強さを掛けた後）。筋斗雲に乗っている間は、乗る時の強さと上限で傾け、
// 水平の速さ speed に応じて前へも倒す。ロックオン中の足運びのひねり（look.twist）は、腰を進む向きへ回し、背骨 3 本で
// 同じだけ戻す（上半身は体の向きのまま）。
void ApplySway(const HIKARI::AnimationView& animation, uint64_t handle, PlayerLook& look, float forward, float left,
               bool riding, float speed, float dt) {
    const float hz = look.swaySpeed;
    float leanTarget = look.leanPerAccel * forward;
    float bankTarget = -look.bankPerAccel * left;
    float limit = look.tiltMax;
    if (riding) {
        leanTarget = look.rideLeanPerAccel * forward + look.rideLeanPerSpeed * speed * look.swayStrength;
        bankTarget = -look.rideBankPerAccel * left;
        limit = look.rideTiltMax;
    }
    StepSpring(look.lean, std::clamp(leanTarget, -limit, limit), look.leanFrequency * hz, look.leanDamping, dt);
    StepSpring(look.bank, std::clamp(bankTarget, -limit, limit), look.leanFrequency * hz, look.leanDamping, dt);
    const float lowerShare = 1.0f - look.chestShare;
    const Vec3 up{0.0f, 1.0f, 0.0f};
    const Quat back = AxisAngle(up, -look.twist / 3.0f);
    look.swaySpine = kIdentity;
    if (look.twist != 0.0f || look.twistApplied) {
        ApplyModelRotation(animation, handle, look.strideNode, AxisAngle(up, look.twist));
        look.swaySpine = ApplyModelRotation(animation, handle, look.upperBodyNode, back);
        look.twistApplied = look.twist != 0.0f;
    }
    // 吸う力の手応え（StepAbsorbReaction が決めた角度）も足す。
    look.swayLower = ApplyModelRotation(animation, handle, look.leanLowerNode,
                                        Multiply(back, PitchRoll(look.lean.angle * lowerShare + look.absorbLowerPitch,
                                                                 look.bank.angle * lowerShare)));
    look.swayUpper = ApplyModelRotation(
        animation, handle, look.leanUpperNode,
        Multiply(back, PitchRoll(look.lean.angle * look.chestShare + look.absorbUpperPitch,
                                 look.bank.angle * look.chestShare + look.absorbUpperRoll)));
}

// 攻撃のクリップの前隙の進み u（0〜1）を、クリップの進みへ：初めの attackCockShare で start から捻って引き（なめらかに）、
// 残りで撃つ所へ振り出す。振り出しは加速し、撃つ所へ endSlope（振り出しの長さを 1 とした速さ）で届く（3 次の
// Hermite。0 で止まって届く。2 で v² と同じ速さで届く）。
float WindupTime(const PlayerLook& look, float u, float start, float endSlope) {
    const float share = std::clamp(look.attackCockShare, 0.05f, 0.95f);
    if (u < share)
        return Lerp(start, look.attackCockTime, Smooth(u / share));
    const float v = VectorMath::Clamp01((u - share) / (1.0f - share));
    const float d = std::clamp(endSlope, 0.0f, 3.0f);
    return Lerp(look.attackCockTime, look.attackReleaseTime, v * v * (3.0f - 2.0f * v) + d * (v * v * v - v * v));
}

// 撃った後に構えへ戻る形：since / recoveryFrames を、撃つ所の速さのまま出て、なめらかに止まる形へ
// （1 − (1 − x)^attackFollowPower）。
float FollowShape(const PlayerLook& look, float x) {
    return 1.0f - std::pow(1.0f - VectorMath::Clamp01(x), std::clamp(look.attackFollowPower, 1.0f, 10.0f));
}

// 振り出しが撃つ所へ届く速さ（WindupTime の endSlope）：撃った後に戻り始める速さ（クリップの進み/F）とそろえる
// （撃つ瞬間に手が止まって見えないように）。
float SwingEndSlope(const PlayerLook& look, const GourdShot& shot) {
    const float share = std::clamp(look.attackCockShare, 0.05f, 0.95f);
    const float swingFrames = static_cast<float>(std::max(1, GourdShotRules::GetWindupFrames(shot))) * (1.0f - share);
    const float span = std::max(0.001f, look.attackReleaseTime - look.attackCockTime);
    const float follow = (1.0f - look.attackReleaseTime) * std::clamp(look.attackFollowPower, 1.0f, 10.0f) /
                         static_cast<float>(std::max(1, shot.recoveryFrames));
    return follow * swingFrames / span;
}

// 砲撃の様子から、攻撃のクリップの進み（0〜1）を出す。now は固定 tick の時計（補間の端数を含む）。
float AttackTime(const PlayerLook& look, const GourdShot& shot, float now) {
    const float release = look.attackReleaseTime;
    const float start = std::clamp(look.attackStartTime, 0.0f, look.attackCockTime);
    const float slope = SwingEndSlope(look, shot);
    if (shot.phase == GourdShotPhase::Windup) {
        const float u = (now - static_cast<float>(shot.beginTick)) /
                        static_cast<float>(std::max(1, GourdShotRules::GetWindupFrames(shot)));
        return WindupTime(look, VectorMath::Clamp01(u), start, slope);
    }
    // 前隙から撃った tick の、1 つ前の tick からの補間の間は、まだ前隙の終わり（撃つ所の手前。飛ばすと 1 フレームで
    // 振り出す）。連射の 2 発目からは、振り直しの終わりが撃つ所なので要らない。
    const float early = now - static_cast<float>(shot.lastShotTick);
    const int windupFrames = std::max(1, GourdShotRules::GetWindupFrames(shot));
    if (early < 0.0f && shot.lastShotTick <= shot.beginTick + static_cast<uint64_t>(windupFrames))
        return WindupTime(look, VectorMath::Clamp01(1.0f + early / static_cast<float>(windupFrames)), start, slope);
    const float since = std::max(0.0f, early);
    const bool chaining = (shot.attackHeld || shot.attackBuffer > 0) && shot.nextFireTick > shot.lastShotTick;
    if (!chaining)
        return Lerp(release, 1.0f, FollowShape(look, since / static_cast<float>(std::max(1, shot.recoveryFrames))));
    // 連射：次の発射までに、構えへ戻って振り直す（間隔が短い時は撃つ所の前後で小さく突き出す）。構えへ戻り切った所
    // （クリップの終わり）から、1 発目と同じ所（start）へ戻って引く（戻りの跳びは StepUpperBody が前の姿から寄せる）。
    const float interval = static_cast<float>(shot.nextFireTick - shot.lastShotTick);
    const float phase = VectorMath::Clamp01(since / interval);
    if (interval < static_cast<float>(look.chainSwingMinFrames))
        return std::max(0.0f, release - look.chainPumpDepth * std::sin(phase * kTau * 0.5f));
    const float swing =
        std::min(static_cast<float>(std::max(1, GourdShotRules::GetWindupFrames(shot))), 0.6f * interval);
    const float back = interval - swing;
    if (since < back)
        return Lerp(release, 1.0f, since / back);
    return WindupTime(look, VectorMath::Clamp01((since - back) / swing), start, slope);
}

// プレイヤーが持つひょうたん（Gourd）と、同じ物体の砲撃（GourdShot）。
struct HeldGourd {
    HIKARI::ObjectView object;
    Gourd* gourd = nullptr;
    GourdShot* shot = nullptr;
};

HeldGourd FindGourd(HIKARI::ObjectView player) {
    HeldGourd held;
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView object, Gourd& gourd) {
        if (held.gourd != nullptr || !gourd.enabled)
            return;
        const HIKARI::ObjectView owner = HIKARI::Extend::ObjectOf(gourd.player);
        if (!owner.IsValid() || owner.GetHandle().value != player.GetHandle().value)
            return;
        held.object = object;
        held.gourd = &gourd;
        ComponentLookup::ForEachOnObject<GourdShot>(object, [&](HIKARI::ObjectView, GourdShot& shot) {
            if (held.shot == nullptr)
                held.shot = &shot;
        });
    });
    return held;
}

// 付け所の、模型の空間の位置を世界へ（体の物体の描画の姿で）。
bool SocketWorld(const HIKARI::AnimationView& animation, uint64_t handle, const HIKARI::GameProjectTransform& body,
                 std::string_view socket, Vec3& out) {
    HIKARI::GameProjectTransform local{};
    if (socket.empty() ||
        !animation.GetSocketTransform(handle, socket, HIKARI::GameProjectAnimationSocketSpace::Local, local))
        return false;
    const Vec3 scaled{local.position.x * body.scale.x, local.position.y * body.scale.y,
                      local.position.z * body.scale.z};
    out = VectorMath::Add(body.position, Rotate(body.rotation, scaled));
    return true;
}

// 体の向き・大きさの空間のずらしを世界へ（模型の大きさに合わせて伸ばす）。turn を渡すと、先に模型の空間でその分だけ回す
// （背中の付け所の回りに合わせる時）。
Vec3 BodyVector(const HIKARI::GameProjectTransform& body, const HIKARI::Vec3& value,
                Quat turn = Quat{0.0f, 0.0f, 0.0f, 1.0f}) {
    const float scale = body.scale.x;
    return Rotate(body.rotation, Rotate(turn, Vec3{value.x * scale, value.y * scale, value.z * scale}));
}

// ひょうたんの外形を二つの球と見る（PlayerGourd.gltf の断面から測った下と上の膨らみ）：中心からの軸の上の位置
// （Gourd.height の割合。口の側が +）と半径（Gourd.radius の割合）。
struct GourdBulb {
    float along;
    float radius;
};
constexpr std::array<GourdBulb, 2> kGourdBulbs = {{{-0.2f, 0.78f}, {0.26f, 0.63f}}};

// 線分 a〜b の上で p にいちばん近い点。
Vec3 ClosestOnSegment(Vec3 a, Vec3 b, Vec3 p) {
    const Vec3 ab = VectorMath::Difference(b, a);
    const float lengthSquared = VectorMath::Dot(ab, ab);
    const float t = lengthSquared > 1e-8f
                        ? VectorMath::Clamp01(VectorMath::Dot(VectorMath::Difference(p, a), ab) / lengthSquared)
                        : 0.0f;
    return VectorMath::Add(a, VectorMath::Scale(ab, t));
}

// 球（中心 center・半径 radius）を、軸 a〜b の柱の外へ出すずらし。柱の断面は、side の向きに半幅 halfSide、それと
// 直角に halfOther の楕円。入り込んでいなければ 0。入り込んだ深さを depth に（大きい方を）残す。
Vec3 PushOutOfColumn(Vec3 a, Vec3 b, Vec3 side, float halfSide, float halfOther, Vec3 center, float radius,
                     Vec3 fallback, float& depth) {
    const Vec3 offset = VectorMath::Difference(center, ClosestOnSegment(a, b, center));
    const float distance = VectorMath::Length(offset);
    const Vec3 direction = distance > 1e-5f ? VectorMath::Scale(offset, 1.0f / distance) : fallback;
    const float s = VectorMath::Dot(direction, side);
    const float o = std::max(0.0f, 1.0f - s * s);
    const float surface =
        1.0f / std::sqrt(s * s / std::max(halfSide * halfSide, 1e-6f) + o / std::max(halfOther * halfOther, 1e-6f));
    const float inside = surface + radius - distance;
    if (inside <= 0.0f)
        return {};
    depth = std::max(depth, inside);
    return VectorMath::Scale(direction, inside);
}

// 押し出しと回し込みに使う、いまの体の骨（世界）。
struct GourdBones {
    Vec3 hips{}, neck{}, hipL{}, hipR{}, kneeL{}, kneeR{};
    Vec3 side{1.0f, 0.0f, 0.0f};
};

bool ReadGourdBones(const HIKARI::AnimationView& animation, uint64_t handle, const HIKARI::GameProjectTransform& body,
                    GourdBones& bones) {
    if (!SocketWorld(animation, handle, body, "Hips", bones.hips) ||
        !SocketWorld(animation, handle, body, "Neck", bones.neck) ||
        !SocketWorld(animation, handle, body, "LeftUpLeg", bones.hipL) ||
        !SocketWorld(animation, handle, body, "RightUpLeg", bones.hipR) ||
        !SocketWorld(animation, handle, body, "LeftLeg", bones.kneeL) ||
        !SocketWorld(animation, handle, body, "RightLeg", bones.kneeR))
        return false;
    bones.side = VectorMath::Normalize(VectorMath::Difference(bones.hipR, bones.hipL), Vec3{1.0f, 0.0f, 0.0f});
    return true;
}

// 背中（from）と手（to）の間を、まっすぐ（胴を通り抜ける）ではなく、胴の軸（Hips から Neck）の回りに回して運ぶ
// （c-23cc6a）。軸からの向きを回し、軸からの距離と高さは割合 t で寄せる。回る向き（sign：+1 か -1）は運び始めに一度だけ
// 決める（近い方。真後ろと真前の間で毎フレーム向きが替わって跳ばないように）。
Vec3 SwingAroundTorso(const GourdBones& bones, Vec3 from, Vec3 to, float t, int& sign) {
    const Vec3 up = VectorMath::Normalize(VectorMath::Difference(bones.neck, bones.hips), Vec3{0.0f, 1.0f, 0.0f});
    const auto split = [&](Vec3 p, Vec3& radial, float& height) {
        const Vec3 offset = VectorMath::Difference(p, bones.hips);
        height = VectorMath::Dot(offset, up);
        radial = VectorMath::Difference(offset, VectorMath::Scale(up, height));
    };
    Vec3 r0{}, r1{};
    float h0 = 0.0f, h1 = 0.0f;
    split(from, r0, h0);
    split(to, r1, h1);
    const float d0 = VectorMath::Length(r0);
    const float d1 = VectorMath::Length(r1);
    if (d0 < 1e-4f || d1 < 1e-4f)
        return {Lerp(from.x, to.x, t), Lerp(from.y, to.y, t), Lerp(from.z, to.z, t)};
    const Vec3 e1 = VectorMath::Scale(r0, 1.0f / d0);
    const Vec3 e2 = VectorMath::Cross(up, e1);
    float angle = std::atan2(VectorMath::Dot(r1, e2), VectorMath::Dot(r1, e1));
    if (sign == 0)
        sign = angle >= 0.0f ? 1 : -1;
    if (sign > 0 && angle < 0.0f)
        angle += 6.2831853f;
    else if (sign < 0 && angle > 0.0f)
        angle -= 6.2831853f;
    const float turn = angle * t;
    const Vec3 direction =
        VectorMath::Add(VectorMath::Scale(e1, std::cos(turn)), VectorMath::Scale(e2, std::sin(turn)));
    return VectorMath::Add(bones.hips, VectorMath::Add(VectorMath::Scale(direction, Lerp(d0, d1, t)),
                                                       VectorMath::Scale(up, Lerp(h0, h1, t))));
}

// ひょうたん（中心 at・口の向き axis）が胴（Hips から Neck までの楕円の柱）・左右の腿に入り込んだ深さ（depth）と、
// 外へ出すずらし（c-23cc6a）。二つの膨らみを順に押し出し、もう一度見直す。
Vec3 GourdBodyPush(const GourdBones& bones, float scale, const PlayerLook& look, const Gourd& gourd, Vec3 at, Vec3 axis,
                   Vec3 forward, float& depth) {
    depth = 0.0f;
    const float clearance = look.gourdBodyClearance * scale;
    const float halfWidth = look.gourdBodyHalfWidth * scale;
    const float halfDepth = look.gourdBodyHalfDepth * scale;
    const float thigh = look.gourdThighRadius * scale;
    Vec3 push{};
    for (int pass = 0; pass < 2; ++pass) {
        float seen = 0.0f;
        for (const GourdBulb& bulb : kGourdBulbs) {
            const float radius = bulb.radius * gourd.radius + clearance;
            const auto center = [&] {
                return VectorMath::Add(VectorMath::Add(at, push), VectorMath::Scale(axis, bulb.along * gourd.height));
            };
            push = VectorMath::Add(push, PushOutOfColumn(bones.hips, bones.neck, bones.side, halfWidth, halfDepth,
                                                         center(), radius, forward, seen));
            push = VectorMath::Add(push, PushOutOfColumn(bones.hipL, bones.kneeL, bones.side, thigh, thigh, center(),
                                                         radius, forward, seen));
            push = VectorMath::Add(push, PushOutOfColumn(bones.hipR, bones.kneeR, bones.side, thigh, thigh, center(),
                                                         radius, forward, seen));
        }
        if (pass == 0)
            depth = std::max(0.0f, seen - clearance);
    }
    return push;
}

// 模型の物体の大きさを bodyScale にそろえる（足元が原点の模型なので、置き場所はそのままで上へ大きくなる）。
void ApplyBodyScale(HIKARI::ObjectView body, const PlayerLook& look) {
    HIKARI::GameProjectTransform local{};
    if (!body.GetLocalTransform(local))
        return;
    const float scale = std::clamp(look.bodyScale, 0.05f, 10.0f);
    if (local.scale.x == scale && local.scale.y == scale && local.scale.z == scale)
        return;
    local.scale = {scale, scale, scale};
    (void)body.SetLocalTransform(local);
}

// 演出が決めた根の姿（look.showRoot）で模型の物体を置く。プレイヤーの物体からの位置関係は、置き始めた時の模型の
// 局所の姿のまま使う（向きの跳びの遅れは外しておく）。演出が外れた最初のフレームに局所の姿を戻す。置いたら true。
bool PlaceShowRoot(HIKARI::ObjectView body, PlayerLook& look, uint64_t frameIndex) {
    if (look.showRootFrame != frameIndex) {
        if (look.showRootApplied) {
            (void)body.SetLocalTransform(look.showRootSavedLocal);
            look.showRootApplied = false;
            // 戻した向きから測り直す（演出の間の体の向きの変わりを、跳びと見ない）。
            look.turnKnown = false;
        }
        return false;
    }
    if (!look.showRootApplied) {
        HIKARI::GameProjectTransform local{};
        if (!body.GetLocalTransform(local))
            return false;
        local.rotation = NormalizeQuat(Multiply(AxisAngle(Vec3{0.0f, 1.0f, 0.0f}, -look.turnApplied), local.rotation));
        look.turnLag = look.turnLagSpeed = look.turnApplied = 0.0f;
        look.showRootSavedLocal = local;
        look.showRootApplied = true;
    }
    const HIKARI::GameProjectTransform& local = look.showRootSavedLocal;
    HIKARI::GameProjectTransform placed{};
    placed.position = VectorMath::Add(look.showRoot.position, Rotate(look.showRoot.rotation, local.position));
    placed.rotation = NormalizeQuat(Multiply(look.showRoot.rotation, local.rotation));
    placed.scale = local.scale;
    return body.SetWorldTransform(placed).Accepted();
}

// 向きの跳び：体の向きが turnSnapSpeed より速く変わったら（規則が向きを一度に替えた）、模型の物体だけ前の向きに残し、
// 臨界減衰のばねで追いつかせる（初めは止まっていて、なめらかに回り込む）。追いつく長さは跳んだ時の状態で決める：回避の
// 入りは dodgeTurnCatchSeconds、食らって向き直る時は hitTurnCatchSeconds（どちらも体がすぐ大きく進むので、模型が
// 横を向いたまま進むと足が流れる）、ほかは turnCatchSeconds。模型の物体の向き（親のプレイヤーの空間）には、前の
// フレームから変わった分だけ上の軸で掛ける（ほかの向きは触らない）。
void StepTurnLag(HIKARI::ObjectView body, PlayerLook& look, const Player& player, Quat rotation, float dt) {
    const float yaw = YawOf(rotation);
    if (look.turnKnown && dt > 0.0f) {
        const float delta = WrapDegrees(yaw - look.turnYaw);
        if (std::fabs(delta) > look.turnSnapSpeed * dt) {
            const PlayerState state = PlayerRules::GetState(player);
            look.turnCatchNow = state == PlayerState::Roll ? look.dodgeTurnCatchSeconds
                                : state == PlayerState::Stagger || state == PlayerState::Knockback
                                    ? look.hitTurnCatchSeconds
                                    : look.turnCatchSeconds;
            look.turnLag = look.turnCatchNow > 0.0f ? WrapDegrees(look.turnLag - delta) : 0.0f;
        }
    }
    look.turnYaw = yaw;
    look.turnKnown = true;
    if (look.turnCatchNow <= 0.0f) {
        look.turnLag = look.turnLagSpeed = 0.0f;
    } else {
        // 臨界減衰（追いつく長さで初めの角度の 4 % まで戻る）。硬いばねなので刻まずに解いた形で進める。
        const float w = 5.0f / look.turnCatchNow;
        const float decay = std::exp(-w * dt);
        const float carry = look.turnLagSpeed + w * look.turnLag;
        look.turnLag = (look.turnLag + carry * dt) * decay;
        look.turnLagSpeed = (look.turnLagSpeed - w * carry * dt) * decay;
        if (std::fabs(look.turnLag) < 0.01f && std::fabs(look.turnLagSpeed) < 0.1f)
            look.turnLag = look.turnLagSpeed = 0.0f;
    }
    const float change = look.turnLag - look.turnApplied;
    if (change == 0.0f)
        return;
    HIKARI::GameProjectTransform local{};
    if (!body.GetLocalTransform(local))
        return;
    local.rotation = NormalizeQuat(Multiply(AxisAngle(Vec3{0.0f, 1.0f, 0.0f}, change), local.rotation));
    if (body.SetLocalTransform(local).Accepted())
        look.turnApplied = look.turnLag;
}

// 重ねのクリップの長さ（秒）。
float LayerClipSeconds(const PlayerLook& look, const std::string* clip) {
    if (clip == &look.attackClip)
        return look.attackClipSeconds;
    if (clip == &look.absorbClip)
        return look.absorbClipSeconds;
    if (clip == &look.absorbBraceClip)
        return look.absorbBraceClipSeconds;
    if (clip == &look.absorbDrawClip)
        return look.absorbDrawClipSeconds;
    if (clip == &look.healClip)
        return look.healClipSeconds;
    return look.sheatheClipSeconds;
}

// 骨に、傾き・ひねりの足し分（ApplySway がこのフレームに掛けたもの）があればそれを返す。
Quat SwayOffset(const PlayerLook& look, std::string_view node) {
    if (node == look.upperBodyNode)
        return look.swaySpine;
    if (node == look.leanLowerNode)
        return look.swayLower;
    if (node == look.leanUpperNode)
        return look.swayUpper;
    return kIdentity;
}

// 上半身の骨に、前の姿との差を 1 − k だけ残して掛ける（傾き・ひねりの足し分の手前に）。k が 1 なら傾き・ひねりだけに戻す。
void SetCatchOffsets(const HIKARI::AnimationView& animation, uint64_t handle, const PlayerLook& look, float k) {
    for (size_t i = 1; i < kCatchNames.size(); ++i) {
        const std::string_view node = kCatchNames[i];
        const bool swayed = node == look.upperBodyNode || node == look.leanLowerNode || node == look.leanUpperNode;
        if (k >= 1.0f && !swayed) {
            (void)animation.ClearNodeLocalTransformOffset(handle, node);
            continue;
        }
        HIKARI::GameProjectTransform offset{};
        offset.rotation =
            NormalizeQuat(Multiply(VectorMath::Nlerp(look.catchRotation[i - 1], kIdentity, k), SwayOffset(look, node)));
        (void)animation.SetNodeLocalTransformOffset(handle, node, offset);
    }
}

// 重ねを clip（time はクリップの進み）へ替える前に、前のフレームに描いた上半身の骨の局所の回りと、新しいクリップの
// その時の姿の局所の回りの差を取る（替えた時に前の姿のまま残し、StepLayerCatch が寄せる）。新しいクリップの姿は、骨の
// 足し分を外して取り出す（取り出しにも足し分が掛かるため）。preserveRoot は、重ねの根（背骨の根）をクリップの模型の空間
// の向きのまま置く入れ方（回復）。取れたら true（混ぜずに替えてよい）。
bool BeginLayerCatch(const HIKARI::AnimationView& animation, uint64_t handle, PlayerLook& look, const std::string& clip,
                     float clipSeconds, float time, bool preserveRoot) {
    constexpr size_t count = kCatchNames.size();
    std::array<HIKARI::GameProjectTransform, count> drawn{};
    for (size_t i = 0; i < count; ++i) {
        if (!animation.GetSocketTransform(handle, kCatchNames[i], HIKARI::GameProjectAnimationSocketSpace::Local,
                                          drawn[i]))
            return false;
    }
    for (size_t i = 1; i < count; ++i)
        (void)animation.ClearNodeLocalTransformOffset(handle, kCatchNames[i]);
    // 1 回に取り出せる付け所は kSampleBatch まで（エンジンの上限）なので、分けて取り出す（同じ時の同じ姿）。
    std::array<HIKARI::GameProjectTransform, count> sampled{};
    const float seconds = VectorMath::Clamp01(time) * std::max(0.05f, clipSeconds);
    bool ok = true;
    for (size_t first = 0; first < count && ok; first += kSampleBatch) {
        const size_t n = std::min(kSampleBatch, count - first);
        ok = animation.SampleSocketTransformsAtTime(
            handle, clip, seconds, 0u, kCatchNames.data() + first, static_cast<uint32_t>(n),
            HIKARI::GameProjectAnimationSocketSpace::Local, sampled.data() + first);
    }
    for (size_t i = 1; i < count; ++i) {
        if (!ok) {
            look.catchRotation[i - 1] = kIdentity;
            continue;
        }
        const size_t parent = static_cast<size_t>(kCatchParents[i]);
        const Quat before = Multiply(Conjugate(drawn[parent].rotation), drawn[i].rotation);
        const Quat parentAfter = i == 1 && preserveRoot ? drawn[parent].rotation : sampled[parent].rotation;
        const Quat after = Multiply(Conjugate(parentAfter), sampled[i].rotation);
        look.catchRotation[i - 1] =
            NormalizeQuat(Multiply(Multiply(Conjugate(after), before), Conjugate(SwayOffset(look, kCatchNames[i]))));
    }
    // 取れなかった時も、外した足し分（傾き・ひねり）はこのフレームのうちに掛け直す。
    look.catchLeft = ok ? look.layerCatchSeconds : 0.0f;
    look.catchApplied = true;
    return ok;
}

// 重ねを替えた後、上半身の骨に残した前の姿との差を、layerCatchSeconds でなめらかに消す。
void StepLayerCatch(const HIKARI::AnimationView& animation, uint64_t handle, PlayerLook& look, float dt) {
    if (!look.catchApplied)
        return;
    const float k = look.layerCatchSeconds > 0.0f ? Smooth(1.0f - look.catchLeft / look.layerCatchSeconds) : 1.0f;
    SetCatchOffsets(animation, handle, look, k);
    if (look.catchLeft <= 0.0f) {
        look.catchApplied = false;
        return;
    }
    look.catchLeft = std::max(0.0f, look.catchLeft - dt);
}

// ひょうたんを右手だけに置く度合いを、目標へ seconds（ふだんは gourdCarrySeconds、演出が持たせる間は showHandSeconds）で
// 寄せる（重ねが打ち切られた・替わった時に、右手と両手の間を 1 フレームで跳ばないように）。ひょうたんが背中にある間（前の
// フレームの持ち替えが 0）は見えないのですぐ合わせる。
void StepRightHand(PlayerLook& look, float target, float dt, float seconds) {
    const float goal = VectorMath::Clamp01(target);
    if (look.carry <= 0.0f || seconds <= 0.0f) {
        look.rightHand = goal;
        return;
    }
    const float step = dt / seconds;
    look.rightHand =
        look.rightHand < goal ? std::min(goal, look.rightHand + step) : std::max(goal, look.rightHand - step);
}

// 左手だけに置く度合いを、右手と同じ決まりで寄せる。
void StepLeftHand(PlayerLook& look, float target, float dt, float seconds) {
    const float goal = VectorMath::Clamp01(target);
    if (look.carry <= 0.0f || seconds <= 0.0f) {
        look.leftHand = goal;
        return;
    }
    const float step = dt / seconds;
    look.leftHand = look.leftHand < goal ? std::min(goal, look.leftHand + step) : std::max(goal, look.leftHand - step);
}

// 演出で飲む間に口を口元へ向ける度合いを、showMouthSeconds で寄せる。
void StepShowMouth(PlayerLook& look, float target, float dt) {
    const float goal = VectorMath::Clamp01(target);
    if (look.showMouthSeconds <= 0.0f) {
        look.showMouth = goal;
        return;
    }
    const float step = dt / look.showMouthSeconds;
    look.showMouth =
        look.showMouth < goal ? std::min(goal, look.showMouth + step) : std::max(goal, look.showMouth - step);
}

// 演出がひょうたんを手に持たせる間（look.showHold）：その時から手に持ち（持ち替えの時刻は演出の表が動きに合わせて
// 決めるので、時間で運ばない）、右手・両手・左手の間は showHandSeconds で寄せる。手に持つかを返す。
bool HoldForShow(PlayerLook& look, float dt) {
    look.carryDriven = true;
    look.carryTarget = 1.0f;
    look.aiming = false;
    StepRightHand(look, look.showHold == kPlayerShowHoldRight ? 1.0f : 0.0f, dt, look.showHandSeconds);
    StepLeftHand(look, look.showHold == kPlayerShowHoldLeft ? 1.0f : 0.0f, dt, look.showHandSeconds);
    StepShowMouth(look, look.showHold == kPlayerShowHoldDrink ? 1.0f : 0.0f, dt);
    return true;
}

// 0（a 以前）から 1（b 以後）へ、まっすぐ上がる。a == b なら段。
float Ramp(float x, float a, float b) {
    if (b <= a)
        return x >= a ? 1.0f : 0.0f;
    return VectorMath::Clamp01((x - a) / (b - a));
}

// 回復の上半身のクリップの進み（0〜1）。回復を始めてからの F を、回復が起きる F（healApplyFrame）に飲む所
// （healDrinkTime）が来る速さで、初めから終わりまで同じ速さで進める。回復の状態を出た後も、canTail の間（通常の状態で、
// 撃つ・吸うを始めていない）は同じ速さで流し切る。負は流していない。
float StepHealClock(PlayerLook& look, const Player& player, bool canTail, float alpha, float dt) {
    if (player.state == PlayerState::Heal) {
        look.healElapsed = static_cast<float>(player.stateFrame) + VectorMath::Clamp01(alpha);
    } else if (look.healElapsed >= 0.0f && canTail) {
        look.healElapsed += dt / FixedTick::Seconds(1);
    } else {
        look.healElapsed = -1.0f;
    }
    if (look.healElapsed < 0.0f || look.healClip.empty())
        return -1.0f;
    const float apply = static_cast<float>(std::clamp(player.healApplyFrame, 1, std::max(1, player.healFrames)));
    const float time = std::clamp(look.healDrinkTime, 0.05f, 0.95f) * look.healElapsed / apply;
    if (time >= 1.0f) {
        look.healElapsed = -1.0f;
        return -1.0f;
    }
    return time;
}

// 上半身の重ね：撃つ・吸う間（と、その後 holdLingerSeconds の間）は、攻撃・吸い込みのクリップを重ね、抱えている時間が
// 切れたら収めるクリップを流し切る。回復の間（と、その後の流し切り）は回復のクリップを重ねる（healTime がクリップの
// 進み。負なら流していない）。ローリング・怯み・倒れの間と、筋斗雲に乗っているだけの間は重ねない（体の動きの
// クリップに任せる。free が偽）。筋斗雲に乗ったまま吸う間は、乗る構えの上に重ねる。
// ひょうたんの持ち方も決める：撃つ・吸う・抱えている間は両手の間（持ち替えは時間で）、回復と収める間はクリップの手の
// 動きに合わせて、背中と手の持ち替え（look.carryTarget）と右手だけに置く度合い（look.rightHand）を進みで決める。
// 手に持つかを返す。撃つ・吸う間か（ひょうたんの口を狙いへ向けるか）は look.aiming に残す。
// 地上で吸う間（stance）は、ひょうたんが背中にあれば取り出すクリップを absorbDrawSeconds で流し（持ち替えはその進みで
// 決める）、その後は踏ん張る構えのクリップを繰り返す。どちらも上半身の向きをクリップのまま保つ入れ方（下の体の脚は
// 向きを追って残るので、腰に乗せると上半身が脚と一緒に回る）。
bool StepUpperBody(const HIKARI::AnimationView& animation, uint64_t handle, PlayerLook& look, const HeldGourd& held,
                   bool free, bool shooting, bool absorbing, bool stance, float healTime, float alpha, float dt) {
    if (!free) {
        look.holdLeft = 0.0f;
    } else if (shooting || absorbing) {
        look.holdLeft = look.holdLingerSeconds;
    } else {
        look.holdLeft = std::max(0.0f, look.holdLeft - dt);
    }
    // 地上で吸い始めた時、ひょうたんが背中にあれば取り出す動きから（もう手に持っていれば構えから）。
    const bool drawOk = !look.absorbDrawClip.empty() && look.failedClip != look.absorbDrawClip;
    if (!absorbing || !stance) {
        look.drawClock = -1.0f;
        look.braceStart = 0.0f;
    } else if (look.absorbClock <= 0.0f) {
        look.drawClock = drawOk && look.carry < 0.5f ? 0.0f : -1.0f;
        look.braceStart = 0.0f;
    }
    look.absorbClock = absorbing ? look.absorbClock + dt : 0.0f;
    const bool healing = healTime >= 0.0f;
    const bool lingering = free && !healing && (shooting || absorbing || look.holdLeft > 0.0f);
    // 収める：撃つ・吸うのを終えて抱えている時間が切れた時に始め、流し切る。
    const bool sheatheOk = !look.sheatheClip.empty() && look.failedClip != look.sheatheClip;
    if (!free || healing || shooting || absorbing || !sheatheOk)
        look.sheatheClock = -1.0f;
    else if (look.wasHolding && !lingering)
        look.sheatheClock = 0.0f;
    else if (look.sheatheClock >= 0.0f)
        look.sheatheClock += dt * look.motionSpeed;
    look.wasHolding = lingering;
    float sheathe = look.sheatheClock >= 0.0f ? look.sheatheClock / std::max(0.05f, look.sheatheClipSeconds) : -1.0f;
    if (sheathe >= 1.0f) {
        look.sheatheClock = -1.0f;
        sheathe = -1.0f;
    }
    // 回復を始めた時に、もう手に持っていたら（撃った後に抱えたまま回復した）、背中から取り直さない。
    if (healing && !look.healActive)
        look.healStartHeld = look.carry > 0.5f;
    look.healActive = healing;

    look.aiming = lingering && (shooting || absorbing);
    look.carryDriven = false;
    float rightTarget = 0.0f;
    if (!healing && sheathe < 0.0f && !lingering) {
        StepRightHand(look, rightTarget, dt, look.gourdCarrySeconds);
        if (!look.layerClip.empty()) {
            (void)animation.ClearMaskedPoseLayer(handle, look.layerBlendSeconds);
            look.layerClip.clear();
        }
        return false;
    }
    const float width = std::max(0.0f, look.healCarryWidth);
    const float hands = std::max(0.0f, look.handShiftWidth);
    const std::string* clip = &look.attackClip;
    float time = 0.0f;
    if (healing) {
        clip = &look.healClip;
        time = healTime;
        const float grab = look.healStartHeld ? 1.0f : Ramp(time, look.healGrabTime - width, look.healGrabTime);
        look.carryDriven = true;
        look.carryTarget = grab * (1.0f - Ramp(time, look.healReleaseTime, look.healReleaseTime + width));
        rightTarget = 1.0f - Ramp(time, look.healOneHandUntil, look.healOneHandUntil + hands) +
                      Ramp(time, look.healOneHandFrom, look.healOneHandFrom + hands);
    } else if (sheathe >= 0.0f) {
        clip = &look.sheatheClip;
        time = sheathe;
        look.carryDriven = true;
        look.carryTarget = 1.0f - Ramp(time, look.sheatheReleaseTime, look.sheatheReleaseTime + width);
        rightTarget = Ramp(time, look.sheatheOneHandFrom, look.sheatheOneHandFrom + hands);
    } else if (shooting) {
        // 描画は 1 つ前の tick の終わりから、いまの tick の終わりへ補間している。
        const float now = static_cast<float>(held.shot->processedTick) - 1.0f + VectorMath::Clamp01(alpha);
        time = AttackTime(look, *held.shot, now);
    } else if (absorbing && stance) {
        if (look.drawClock >= 0.0f) {
            look.drawClock += dt * look.motionSpeed;
            const float drawTime = look.drawClock / std::max(0.05f, look.absorbDrawSeconds);
            if (drawTime < 1.0f) {
                clip = &look.absorbDrawClip;
                time = drawTime;
                const float grab = look.absorbDrawGrabTime;
                look.carryDriven = true;
                look.carryTarget = Ramp(time, grab - std::max(0.0f, look.absorbDrawCarryWidth), grab);
                rightTarget = 1.0f - Ramp(time, look.absorbDrawBothHandsTime, look.absorbDrawBothHandsTime + hands);
            } else {
                look.drawClock = -1.0f;
                look.braceStart = look.absorbClock; // 取り出しの終わりは構えの初めの姿
            }
        }
        if (look.drawClock < 0.0f) {
            clip = &look.absorbBraceClip;
            const float loop = std::max(0.1f, look.absorbBraceClipSeconds);
            time = std::fmod(std::max(0.0f, look.absorbClock - look.braceStart) * look.motionSpeed, loop) / loop;
        }
    } else if (absorbing) {
        clip = &look.absorbClip;
        const float loop = std::max(0.1f, look.absorbLoopSeconds);
        time = std::fmod(look.absorbClock, loop) / loop;
    }
    // 上半身の向きをクリップのまま保つ入れ方：回復と、地上で吸う間の取り出し・構え。
    const bool preserve = healing || clip == &look.absorbDrawClip || clip == &look.absorbBraceClip;
    StepRightHand(look, rightTarget, dt, look.gourdCarrySeconds);
    const float previousTime = look.layerTime;
    look.layerTime = VectorMath::Clamp01(time);
    // 重ねを別のクリップへ替える時は、混ぜずに替え、上半身の骨を前の姿から寄せる（エンジンは重ねのクリップを替える時、
    // 前の重ねからは混ぜられず下の体の姿から混ぜ直すので、手が一度下がって戻る）。撃った後に抱えている姿から収める
    // 動きへも混ぜない（収めるクリップの初めは、書き出しで攻撃の最初の姿へ寄せてある）。
    // 同じクリップのまま進みが大きく跳んだ時も同じく寄せる。
    // 取り出しの終わりから構えの初めへは、同じ姿なのでそのまま替える。構えの繰り返しの継ぎ目も跳びと見ない。
    const bool seamless = clip == &look.absorbBraceClip && look.layerClip == look.absorbDrawClip;
    const bool wrapped = clip == &look.absorbBraceClip && previousTime - look.layerTime > 0.5f;
    const bool switching = !look.layerClip.empty() && look.layerClip != *clip && !seamless;
    const bool jumped = !look.layerClip.empty() && look.layerClip == *clip && !wrapped &&
                        std::fabs(look.layerTime - previousTime) > kLayerJumpTime;
    const bool caught =
        (switching || jumped) && look.layerCatchSeconds > 0.0f &&
        BeginLayerCatch(animation, handle, look, *clip, LayerClipSeconds(look, clip), look.layerTime, preserve);
    const float blend = caught || seamless || (clip == &look.sheatheClip && look.layerClip == look.attackClip)
                            ? 0.0f
                            : look.layerBlendSeconds;
    // 回復は、上半身の向きをクリップのまま保つ（待機の腰は斜めを向くので、腰に乗せると両手とひょうたんが横へずれる）。
    const bool placed =
        preserve ? animation.SetMaskedPoseLayerWithRootAlignment(
                       handle, *clip, look.upperBodyNode, look.layerTime, 1.0f, blend,
                       HIKARI::GameProjectAnimationLayerRootAlignment::PreserveModelRotation)
                 : animation.SetMaskedPoseLayer(handle, *clip, look.upperBodyNode, look.layerTime, 1.0f, blend);
    if (placed) {
        look.layerClip = *clip;
    } else if (clip == &look.sheatheClip) {
        look.failedClip = look.sheatheClip; // 模型に収めるクリップが無い：時間で背中へ戻す
    } else if (clip == &look.absorbDrawClip) {
        // 模型に取り出すクリップが無い：取り出さずに構え、時間で持ち替える。
        look.failedClip = look.absorbDrawClip;
        look.drawClock = -1.0f;
        look.carryDriven = false;
    }
    return look.carryDriven ? look.carryTarget > 0.0f : true;
}

// 背中の付け所の、待機の初めの姿からの回り（模型の空間）。背中に負ったひょうたんを胴に付けて回すのに使う（回避の前転・
// 吹っ飛び・倒れ・走りの前傾で、胴と一緒に傾く）。待機の初めの姿では回らないので、背中の置き方の項目は立った姿で
// 合わせたまま使える。読めない時は回さない。
Quat BackTurn(const HIKARI::AnimationView& animation, uint64_t handle, PlayerLook& look) {
    constexpr int kRestTries = 120;
    const Quat none{0.0f, 0.0f, 0.0f, 1.0f};
    HIKARI::GameProjectTransform now{};
    if (look.backSocket.empty() ||
        !animation.GetSocketTransform(handle, look.backSocket, HIKARI::GameProjectAnimationSocketSpace::Local, now))
        return none;
    if (look.backRestClip != look.idleClip) {
        // 待機のクリップが替わった：立った姿を取り直す。
        look.backRestClip = look.idleClip;
        look.backRestKnown = false;
        look.backRestTries = kRestTries;
    }
    if (!look.backRestKnown && look.backRestTries > 0) {
        --look.backRestTries;
        const std::string_view names[] = {look.backSocket};
        HIKARI::GameProjectTransform rest{};
        if (animation.SampleSocketTransformsAtTime(handle, look.idleClip, 0.0f, 0u, names, 1u,
                                                   HIKARI::GameProjectAnimationSocketSpace::Local, &rest)) {
            look.backRest = rest.rotation;
            look.backRestKnown = true;
        }
    }
    return look.backRestKnown ? Multiply(now.rotation, Conjugate(look.backRest)) : none;
}

// ひょうたんの置き場所：抱えている間は両手の付け所の間（右手だけで持つ間は右手の付け所）、ほかは背中の付け所。
// 両手・右手からのずらしは胸の向き（背中の付け所の回り）で回す（攻撃で胸が捻れても手から離れない）。持ち替えは、撃つ・
// 吸うでは gourdCarrySeconds で混ぜ、回復と収める動きではクリップの進みで決めた度合い（look.carryTarget）にする。
// 口の向き（体の持つ向き）は、背中では胴に付いて回る gourdBackAxis、抱えている間は体の向きの gourdHoldAxis で、持ち替えの
// 度合いで間を回す。撃つ・吸う間は、その向きから狙いへ gourdAimSeconds で回す（Gourd.carryAim。終えたら戻す）。
// 回復で持った時は、背中へ戻し終わるまで、両手の間から healHoldOffset に置き、口を頭へ向ける（背中の向きから
// 持ち替えの度合いで回す）。撃つ・吸うで持ち直したら、いつもの置き方へ戻る。
// 付け所が読めない時は、ひょうたんは元の肩の追従に戻る。
void StepGourd(const HIKARI::AnimationView& animation, uint64_t handle, HIKARI::ObjectView playerObject,
               const HIKARI::GameProjectTransform& body, PlayerLook& look, const HeldGourd& held, const Player& player,
               bool holding, bool healing, float dt) {
    if (held.gourd == nullptr)
        return;
    Gourd& gourd = *held.gourd;
    Vec3 left{}, right{}, back{};
    const bool handsOk = SocketWorld(animation, handle, body, look.handLeftSocket, left) &&
                         SocketWorld(animation, handle, body, look.handRightSocket, right);
    const bool backOk = SocketWorld(animation, handle, body, look.backSocket, back);
    HIKARI::GameProjectTransform playerTransform{};
    if (!handsOk || !backOk || !playerObject.GetWorldTransform(playerTransform)) {
        gourd.carryValid = false;
        look.carryPlaced = false;
        return;
    }
    const float step = look.gourdCarrySeconds > 0.0f ? dt / look.gourdCarrySeconds : 1.0f;
    if (look.carryDriven)
        look.carry = VectorMath::Clamp01(look.carryTarget);
    else
        look.carry =
            look.carryPlaced ? std::clamp(look.carry + (holding ? step : -step), 0.0f, 1.0f) : (holding ? 1.0f : 0.0f);
    look.carryPlaced = true;
    if (healing)
        look.drinking = true;
    else if (holding || look.carry <= 0.0f)
        look.drinking = false;
    const Quat turn = BackTurn(animation, handle, look);
    const float one = VectorMath::Clamp01(look.rightHand);
    const float leftOne = VectorMath::Clamp01(look.leftHand);
    const Vec3 middle = VectorMath::Scale(VectorMath::Add(left, right), 0.5f);
    // 回復で飲む間は、上半身をクリップのまま（模型の空間で）重ねるので、両手の間からのずらしは体の向きで決める。
    const Vec3 both =
        look.drinking ? BodyVector(body, look.healHoldOffset) : BodyVector(body, look.gourdHoldOffset, turn);
    const Vec3 single = BodyVector(body, look.gourdHandOffset, turn);
    // 左手だけで持つ時は、右手からのずらしを左右へ写す。
    const HIKARI::Vec3 mirrored{-look.gourdHandOffset.x, look.gourdHandOffset.y, look.gourdHandOffset.z};
    const Vec3 singleLeft = BodyVector(body, mirrored, turn);
    const Vec3 hand = VectorMath::Lerp(VectorMath::Lerp(middle, right, one), left, leftOne);
    const Vec3 hold = VectorMath::Add(hand, VectorMath::Lerp(VectorMath::Lerp(both, single, one), singleLeft, leftOne));
    const Vec3 slung = VectorMath::Add(back, BodyVector(body, look.gourdBackOffset, turn));
    const float mix = Smooth(look.carry);
    GourdBones bones{};
    const bool bonesOk = ReadGourdBones(animation, handle, body, bones);
    // 背中と手の間を運ぶ間は、胴の回りに回して運ぶ（gourdSwing の割合だけ。回復で飲む時は手元で持ち替えるので、まっすぐ）。
    Vec3 at{Lerp(slung.x, hold.x, mix), Lerp(slung.y, hold.y, mix), Lerp(slung.z, hold.z, mix)};
    if (mix <= 0.0f || mix >= 1.0f || look.drinking || !bonesOk) {
        look.gourdSwingSign = 0;
    } else if (look.gourdSwing > 0.0f) {
        const Vec3 around = SwingAroundTorso(bones, slung, hold, mix, look.gourdSwingSign);
        const float share = VectorMath::Clamp01(look.gourdSwing);
        at = {Lerp(at.x, around.x, share), Lerp(at.y, around.y, share), Lerp(at.z, around.z, share)};
    }
    const Vec3 facing = PlayerRules::GetFacing(player);
    const Vec3 backAxis = VectorMath::Normalize(BodyVector(body, look.gourdBackAxis, turn), Vec3{0.0f, 1.0f, 0.0f});
    Vec3 axis = backAxis;
    const float aimStep = look.gourdAimSeconds > 0.0f ? dt / look.gourdAimSeconds : 1.0f;
    look.aim = std::clamp(look.aim + (look.aiming && holding && !look.drinking ? aimStep : -aimStep), 0.0f, 1.0f);
    if (!look.drinking) {
        // 背中の負い所（slung）の近くでは、背中に負う向きに寄せる（収める時、右手で背中へ運ぶ間に、抱える向き＝前へ
        // 寝かせたまま胴を貫かないように。届いた所で背中の向きにそろう）。
        const float nearBack = look.gourdAxisNearBack > 0.0f
                                   ? VectorMath::Clamp01(VectorMath::Length(VectorMath::Difference(at, slung)) /
                                                         (look.gourdAxisNearBack * body.scale.x))
                                   : 1.0f;
        axis = VectorMath::TurnToward(backAxis, VectorMath::Normalize(BodyVector(body, look.gourdHoldAxis), backAxis),
                                      std::min(mix, Smooth(nearBack)));
        // 演出で飲む間：両手の間に置いたまま、口だけを口元（頭の骨から healMouthOffset）へ向ける。
        Vec3 head{};
        if (look.showMouth > 0.0f && SocketWorld(animation, handle, body, look.headNode, head)) {
            const Vec3 mouth = VectorMath::Add(head, BodyVector(body, look.healMouthOffset));
            axis = VectorMath::TurnToward(axis, VectorMath::Normalize(VectorMath::Difference(mouth, at), axis),
                                          Smooth(look.showMouth));
        }
    } else {
        // 口元（頭の骨から healMouthOffset）へ向ける。頭が読めない時は、体の後ろ上へ向ける。
        Vec3 head{};
        const Vec3 toHead =
            SocketWorld(animation, handle, body, look.headNode, head)
                ? VectorMath::Normalize(
                      VectorMath::Difference(VectorMath::Add(head, BodyVector(body, look.healMouthOffset)), at), axis)
                : VectorMath::Normalize(BodyVector(body, HIKARI::Vec3{0.0f, 0.4f, -1.0f}), axis);
        axis = VectorMath::Normalize(
            Vec3{Lerp(axis.x, toHead.x, mix), Lerp(axis.y, toHead.y, mix), Lerp(axis.z, toHead.z, mix)}, toHead);
    }
    gourd.carryValid = true;
    // 口を狙いへ向ける割合（撃つ・吸う間だけ。背中に負う時・抱えて休めている時・回復で飲む時は carryAxis のまま）。
    gourd.carryAim = look.drinking ? 0.0f : Smooth(look.aim);
    // 胴・腿に入り込んだら外へ押し出す（回復で飲む間は口元に付けるので押さない。深さは記録のために測る）。口の向きは
    // GourdSystem::ApplyCarryAxis と同じく、体の持つ向きから狙いへ carryAim だけ回した向き。
    const Vec3 drawAxis = VectorMath::TurnToward(axis, gourd.drawFreeAim, gourd.carryAim);
    look.gourdDepth = 0.0f;
    const Vec3 push =
        bonesOk ? GourdBodyPush(bones, body.scale.x, look, gourd, at, drawAxis, facing, look.gourdDepth) : Vec3{};
    const float pushShare = look.drinking ? 0.0f : VectorMath::Clamp01(look.gourdBodyPush);
    at = VectorMath::Add(at, VectorMath::Scale(push, pushShare));
    look.gourdPushed = VectorMath::Length(push) * pushShare;
    gourd.carryOffset = GourdSystem::ToCarryAxes(VectorMath::Difference(at, playerTransform.position), facing);
    gourd.carryAxis = GourdSystem::ToCarryAxes(axis, facing);
    GourdSystem::PlaceCarried(held.object, gourd, playerTransform.position, facing);
}

void Step(HIKARI::WorldView& world, HIKARI::ObjectView object, PlayerLook& look, const Player& player, float alpha,
          float dt) {
    const HIKARI::ObjectView body = HIKARI::Extend::ObjectOf(look.bodyObject);
    const HIKARI::AnimationView animation = world.GetAnimation();
    if (!body.IsValid() || !animation.IsValid())
        return;
    const uint64_t handle = body.GetHandle().value;
    HIKARI::GameProjectTransform transform{};
    if (!object.GetWorldTransform(transform))
        return;
    ApplyBodyScale(body, look);
    const uint64_t frameIndex = HIKARI::Extend::CurrentFrame().frameIndex;
    if (!PlaceShowRoot(body, look, frameIndex))
        StepTurnLag(body, look, player, transform.rotation, dt);

    TrackMotion(look, transform.position, dt);
    const float speed = std::sqrt(look.velocity.x * look.velocity.x + look.velocity.z * look.velocity.z);
    const Vec3 localAccel = Rotate(Conjugate(transform.rotation), look.accel);
    const PlayerState state = PlayerRules::GetState(player);
    const bool riding = state == PlayerState::Ride;
    HIKARI::GameProjectKinematicState kinematic{};
    const bool grounded = world.GetMotion().GetKinematicState(object.GetHandle().value, kinematic) &&
                          kinematic.groundState == HIKARI::GameProjectGroundState::OnGround;
    const HeldGourd held = FindGourd(object);
    const bool shooting = held.shot != nullptr && held.shot->phase != GourdShotPhase::Idle;
    const bool absorbing = held.gourd != nullptr && held.gourd->absorbPhase != GourdAbsorbPhase::Idle;
    // 地上で吸う間の踏ん張り（通常の状態で、状態に合わせた動きを流していない間。模型に構えのクリップが無ければ使わない）。
    const bool stanceOk = !look.absorbBraceClip.empty() && look.failedClip != look.absorbBraceClip;
    const bool stance =
        absorbing && stanceOk && !riding && state == PlayerState::Normal && look.pose == kPoseNone;
    const float modelYaw = YawOf(transform.rotation) + look.turnApplied;
    StepStride(look, player, transform.rotation, riding, speed, stance, modelYaw, dt);
    StepClips(animation, handle, look, player, grounded, riding, speed, stance, dt);
    StepAbsorbReaction(look, held.gourd, absorbing, dt);

    // 食らった時の動きの間は、加速で傾けない（吹っ飛びの急な止まりで体が倒れ込まないように）。
    const bool hit = look.pose != kPoseNone && look.pose != kPoseDodge;
    const float forward = hit ? 0.0f : localAccel.z * look.swayStrength;
    const float left = hit ? 0.0f : localAccel.x * look.swayStrength;
    ApplySway(animation, handle, look, forward, left, riding, speed, dt);

    // ---- ひょうたんを持つ（上半身の重ねと、ひょうたんの置き場所）
    // 上半身の重ねを使える間：通常の状態と、筋斗雲に乗ったまま吸っている間（第 3 段階の追跡戦。吸うのをやめた後の、
    // 抱えたままの間と収める動きも含む）。
    const bool rideHolding = riding && (absorbing || look.holdLeft > 0.0f || look.sheatheClock >= 0.0f);
    const bool free = state == PlayerState::Normal || rideHolding;
    const float healTime =
        StepHealClock(look, player, state == PlayerState::Normal && !shooting && !absorbing, alpha, dt);
    // 演出のクリップを重ねている間は、上半身の重ねを止める（重ねは骨格に 1 つ）。
    const bool acting = PlayerLookCinematic::Step(animation, handle, look);
    // 演出が手に持たせる間は、持つ手の度合いを HoldForShow だけで寄せる（クリップの持ち替え・上半身の重ねも毎フレーム
    // 寄せるので、両方が逆へ寄せると、右手と両手の間で止まったまま動かない。同じ向きなら倍の速さで跳ぶ）。
    const bool showHolding = look.showHoldFrame == frameIndex && look.showHold > 0;
    const float rightHandBefore = look.rightHand;
    bool holding = acting
                       ? PlayerLookCinematic::StepCarry(look, dt)
                       : StepUpperBody(animation, handle, look, held, free, shooting, absorbing, look.stanceOn, healTime,
                                       alpha, dt);
    if (showHolding) {
        look.rightHand = rightHandBefore;
        holding = HoldForShow(look, dt);
    } else {
        StepLeftHand(look, 0.0f, dt, look.gourdCarrySeconds);
        StepShowMouth(look, 0.0f, dt);
    }
    if (!acting)
        StepLayerCatch(animation, handle, look, dt);
    HIKARI::GameProjectTransform bodyTransform{};
    if (body.GetWorldTransform(bodyTransform))
        StepGourd(animation, handle, object, bodyTransform, look, held, player, holding,
                  !acting && healTime >= 0.0f && holding,
                  dt);

    if (look.traceEveryFrames > 0 && ++look.traceCounter >= look.traceEveryFrames) {
        look.traceCounter = 0;
        // 付け所とひょうたんの位置は、プレイヤーの向きの軸（左・上・前 m）で出す。
        Vec3 handL{}, handR{}, back{}, head{};
        const bool sockets = SocketWorld(animation, handle, bodyTransform, look.handLeftSocket, handL) &&
                             SocketWorld(animation, handle, bodyTransform, look.handRightSocket, handR) &&
                             SocketWorld(animation, handle, bodyTransform, look.backSocket, back);
        const Vec3 facing = PlayerRules::GetFacing(player);
        const auto rel = [&](Vec3 at) {
            return GourdSystem::ToCarryAxes(VectorMath::Difference(at, transform.position), facing);
        };
        const bool headOk = SocketWorld(animation, handle, bodyTransform, look.headNode, head);
        const Vec3 l = rel(handL), r = rel(handR), b = rel(back), h = headOk ? rel(head) : Vec3{};
        const Vec3 g = held.gourd != nullptr ? held.gourd->carryOffset : Vec3{};
        const Vec3 ga = held.gourd != nullptr ? held.gourd->carryAxis : Vec3{};
        // 腰と肩の向き：左右の太もも・肩を結ぶ線の、体の向きからの角度（度。左が正）。足運びのひねりの確かめ用。
        const auto lineYaw = [&](std::string_view leftNode, std::string_view rightNode) {
            Vec3 a{}, c{};
            if (!SocketWorld(animation, handle, bodyTransform, leftNode, a) ||
                !SocketWorld(animation, handle, bodyTransform, rightNode, c))
                return 0.0f;
            const Vec3 d = VectorMath::Difference(rel(c), rel(a));
            return std::atan2(d.z, -d.x) / kRadiansPerDegree;
        };
        const float hipYaw = lineYaw("LeftUpLeg", "RightUpLeg");
        const float chestYaw = lineYaw("LeftArm", "RightArm");
        // 左足の位置（mm まで）。繰り返すクリップの継ぎ目で姿が止まっていないかを、フレームごとの動きで見る。
        Vec3 footWorld{};
        const Vec3 foot =
            SocketWorld(animation, handle, bodyTransform, "LeftFoot", footWorld) ? rel(footWorld) : Vec3{};
        const Vec3 footR =
            SocketWorld(animation, handle, bodyTransform, "RightFoot", footWorld) ? rel(footWorld) : Vec3{};
        // ひょうたんの描いた口の向き（狙いと混ぜた後）と、胴の上の向き（背骨の根 → 首）。どちらもプレイヤーの向きの軸。
        const Vec3 drawn =
            held.gourd != nullptr ? GourdSystem::ToCarryAxes(held.gourd->drawAimDirection, facing) : Vec3{};
        Vec3 spineWorld{}, neckWorld{};
        const Vec3 torso =
            SocketWorld(animation, handle, bodyTransform, "Spine", spineWorld) &&
                    SocketWorld(animation, handle, bodyTransform, "Neck", neckWorld)
                ? VectorMath::Normalize(GourdSystem::ToCarryAxes(VectorMath::Difference(neckWorld, spineWorld), facing),
                                        Vec3{0.0f, 1.0f, 0.0f})
                : Vec3{};
        // つま先・腰（足の滑りと、模型が体の中心からずれていないかの確かめ）と、下の体のクリップの進み。
        Vec3 extraWorld{};
        const Vec3 toeL =
            SocketWorld(animation, handle, bodyTransform, "LeftToeBase", extraWorld) ? rel(extraWorld) : Vec3{};
        const Vec3 toeR =
            SocketWorld(animation, handle, bodyTransform, "RightToeBase", extraWorld) ? rel(extraWorld) : Vec3{};
        const Vec3 hipsAt =
            SocketWorld(animation, handle, bodyTransform, "Hips", extraWorld) ? rel(extraWorld) : Vec3{};
        HIKARI::GameProjectAnimationState clipState{};
        const float clipTime = animation.GetState(handle, clipState) ? clipState.normalizedTime : -1.0f;
        GameLog::InfoBounded<1700>(
            "PlayerLook",
            "[PlayerLook] clip=%s rate=%.2f speed=%.2f lean=%.1f bank=%.1f twist=%.1f back=%d hipYaw=%.0f chestYaw=%.0f pose=%d layer=%s layerTime=%.3f hold=%.2f "
            "carry=%.2f carryValid=%d sockets=%d handL=(%.2f,%.2f,%.2f) handR=(%.2f,%.2f,%.2f) back=(%.2f,%.2f,%.2f) "
            "gourd=(%.2f,%.2f,%.2f) gourdAxis=(%.2f,%.2f,%.2f) drink=%d head=(%.2f,%.2f,%.2f) foot=(%.3f,%.3f,%.3f) "
            "draw=(%.3f,%.3f,%.3f) torso=(%.3f,%.3f,%.3f) rh=%.2f cd=%d heal=%.1f sheathe=%.2f stop=%.2f/%d slide=%d "
            "pos=(%.3f,%.3f,%.3f) face=(%.3f,%.3f) footR=(%.3f,%.3f,%.3f) lag=%.1f catch=%.2f gdepth=%.3f gpush=%.3f "
            "toeL=(%.3f,%.3f,%.3f) toeR=(%.3f,%.3f,%.3f) hips=(%.3f,%.3f,%.3f) clipT=%.3f stance=%d stepping=%d "
            "legYaw=%.1f pull=%.2f slash=%.2f kick=%.1f upP=%.1f loP=%.1f drawC=%.3f",
            look.playing.c_str(), look.playRate, speed, look.lean.angle, look.bank.angle, look.twist,
            look.backward ? 1 : 0, hipYaw, chestYaw, look.pose, look.layerClip.empty() ? "-" : look.layerClip.c_str(),
            look.layerTime, look.holdLeft, look.carry, held.gourd != nullptr && held.gourd->carryValid ? 1 : 0,
            sockets ? 1 : 0, l.x, l.y, l.z, r.x, r.y, r.z, b.x, b.y, b.z, g.x, g.y, g.z, ga.x, ga.y, ga.z,
            look.drinking ? 1 : 0, h.x, h.y, h.z, foot.x, foot.y, foot.z, drawn.x, drawn.y, drawn.z, torso.x, torso.y,
            torso.z, look.rightHand, look.carryDriven ? 1 : 0, look.healElapsed, look.sheatheClock, look.stopLeft,
            look.stopFromSlide ? 1 : 0, player.stopSlideFrame, transform.position.x, transform.position.y,
            transform.position.z, facing.x, facing.z, footR.x, footR.y, footR.z, look.turnLag, look.catchLeft,
            look.gourdDepth, look.gourdPushed, toeL.x, toeL.y, toeL.z, toeR.x, toeR.y, toeR.z, hipsAt.x, hipsAt.y,
            hipsAt.z, clipTime, look.stanceOn ? 1 : 0, look.stepping ? 1 : 0, look.legYaw, look.absorbPull,
            look.absorbSlash, look.absorbKick.angle, look.absorbUpperPitch, look.absorbLowerPitch, look.drawClock);
    }
}

} // namespace

void PlayerLookSystem::LateUpdate(HIKARI::WorldView& world, float alpha, float dt) {
    // 描画の間隔が開いた時も、ばねを進める時間に上限を設ける。
    constexpr float kMaxStepSeconds = 0.1f;
    const float step = std::clamp(dt, 0.0f, kMaxStepSeconds);
    ComponentLookup::ForEachGame<PlayerLook>([&](HIKARI::ObjectView object, PlayerLook& look) {
        if (!look.enabled || !look.bodyObject.IsAlive())
            return;
        ComponentLookup::ForEachOnObject<Player>(
            object, [&](HIKARI::ObjectView, Player& player) { Step(world, object, look, player, alpha, step); });
    });
}

} // namespace Project_TD2_2
