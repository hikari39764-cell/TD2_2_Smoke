#include "PlayerLook.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string_view>

#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Project/ProjectLog.h"
#include "../Common/ComponentLookup.h"
#include "../Common/VectorMath.h"
#include "Player.h"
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

// 模型の骨の名前（Library/Handover/c-e33c59/rig_player.py と同じ）。模型の空間：+Y 上・+Z 前・+X 体の左。
constexpr std::string_view kSpine = "Spine";
constexpr std::string_view kChest = "Chest";
constexpr std::array<std::string_view, 4> kSkirtTop{"SkirtF1", "SkirtB1", "SkirtL1", "SkirtR1"};
constexpr std::array<std::string_view, 4> kSkirtTip{"SkirtF2", "SkirtB2", "SkirtL2", "SkirtR2"};
constexpr std::array<std::string_view, 2> kSleeves{"SleeveL", "SleeveR"};
// 回避のクリップの長さを、ローリングの何 F に合わせて作ったか（rig_player.py の Dodge：26 F）。
constexpr float kDodgeClipFrames = 26.0f;
// ばねを解く刻みの上限 (秒)。フレームが長い時は刻んで解く（長い刻みで解くと発散する）。
constexpr float kSpringStep = 1.0f / 120.0f;
// クリップの速さをこれより小さく変える時は送らない（毎フレーム送らない）。
constexpr float kRateEpsilon = 0.02f;
// 加速の上限 (m/s²)。瞬間移動のような飛びで、傾きが振り切れないように。
constexpr float kMaxAccel = 40.0f;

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

float Follow(float now, float target, float seconds, float dt) {
    return seconds <= 0.0f ? target : now + (target - now) * (1.0f - std::exp(-dt / seconds));
}

Vec3 Follow(Vec3 now, Vec3 target, float seconds, float dt) {
    return {Follow(now.x, target.x, seconds, dt), Follow(now.y, target.y, seconds, dt),
            Follow(now.z, target.z, seconds, dt)};
}

// 骨の今の向き（模型の空間）で、模型の空間の回転 rotation を、その骨の節点の局所の足し分へ直して渡す。
void ApplyModelRotation(const HIKARI::AnimationView& animation, uint64_t handle, std::string_view node, Quat rotation) {
    HIKARI::GameProjectTransform pose{};
    if (!animation.GetSocketTransform(handle, node, HIKARI::GameProjectAnimationSocketSpace::Local, pose))
        return;
    HIKARI::GameProjectTransform offset{};
    offset.rotation = Multiply(Multiply(Conjugate(pose.rotation), rotation), pose.rotation);
    (void)animation.SetNodeLocalTransformOffset(handle, node, offset);
}

void ResetMotion(PlayerLook& look) {
    look.velocity = look.lastVelocity = look.accel = {};
    look.yawRate = 0.0f;
    look.lean = look.bank = look.skirtPitch = look.skirtRoll = look.sleevePitch = look.sleeveRoll = {};
}

bool PlayClip(const HIKARI::AnimationView& animation, uint64_t handle, PlayerLook& look, const std::string& clip,
              float blendSeconds, bool loop) {
    if (clip.empty())
        return false;
    if (!animation.CrossFade(handle, clip, blendSeconds, loop ? 1u : 0u, 1u)) {
        if (look.failedClip != clip) {
            look.failedClip = clip;
            char message[256]{};
            std::snprintf(message, sizeof(message),
                          "[PlayerLook] クリップ「%s」を流せません（模型にその名前のクリップが無い）", clip.c_str());
            HIKARI::WriteProjectLog(HIKARI::GameProjectLogLevel::Warning, "PlayerLook", message);
        }
        return false;
    }
    look.playing = clip;
    look.playRate = -1.0f; // 次に速さを必ず送る
    return true;
}

void Step(HIKARI::WorldView& world, HIKARI::ObjectView object, PlayerLook& look, const Player& player, float dt) {
    const HIKARI::ObjectView body = HIKARI::Extend::ObjectOf(look.bodyObject);
    const HIKARI::AnimationView animation = world.GetAnimation();
    if (!body.IsValid() || !animation.IsValid())
        return;
    const uint64_t handle = body.GetHandle().value;
    HIKARI::GameProjectTransform transform{};
    if (!object.GetWorldTransform(transform))
        return;

    // ---- 速さと加速（描画の姿の動きから。模型の空間へ回す）
    const Vec3 position = transform.position;
    if (look.hasLast && dt > 0.0f) {
        const Vec3 moved = VectorMath::Difference(position, look.lastPosition);
        if (VectorMath::Length(moved) > look.teleportDistance) {
            ResetMotion(look);
        } else {
            const Vec3 raw{moved.x / dt, 0.0f, moved.z / dt};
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
    const float speed = std::sqrt(look.velocity.x * look.velocity.x + look.velocity.z * look.velocity.z);
    const Vec3 localAccel = Rotate(Conjugate(transform.rotation), look.accel);

    // ---- クリップ：回避（ローリング）→ 速さの帯（戻る速さを入る速さより小さくして、境目で行き来しない）
    const PlayerState state = PlayerRules::GetState(player);
    const bool rolling = state == PlayerState::Roll;
    const bool riding = state == PlayerState::Ride;
    if (!look.started) {
        look.started = PlayClip(animation, handle, look, look.idleClip, 0.0f, true);
        look.band = 0;
    }
    if (rolling && !look.dodging) {
        look.dodging = PlayClip(animation, handle, look, look.dodgeClip, look.dodgeBlendSeconds, false);
    } else if (!rolling && look.dodging) {
        look.dodging = false;
        look.playing.clear(); // 速さの帯のクリップへ混ぜて戻す
    }
    if (!look.dodging) {
        int band = look.band;
        if (riding) {
            band = 0;
        } else if (band == 0 && speed > look.moveStartSpeed) {
            band = speed > look.runStartSpeed ? 2 : 1;
        } else if (band == 1) {
            band = speed < look.moveStopSpeed ? 0 : (speed > look.runStartSpeed ? 2 : 1);
        } else if (band == 2) {
            band = speed < look.moveStopSpeed ? 0 : (speed < look.runStopSpeed ? 1 : 2);
        }
        const std::string& clip = band == 2 ? look.runClip : (band == 1 ? look.moveClip : look.idleClip);
        if (clip != look.playing && PlayClip(animation, handle, look, clip, look.blendSeconds, true))
            look.band = band;
    }
    float rate = 1.0f;
    if (look.dodging) {
        rate = kDodgeClipFrames / static_cast<float>(std::max(player.rollFrames, 1));
    } else if (look.band == 1) {
        rate = speed / std::max(look.moveClipSpeed, 0.01f);
    } else if (look.band == 2) {
        rate = speed / std::max(look.runClipSpeed, 0.01f);
    }
    if (!look.dodging && look.band != 0)
        rate = std::clamp(rate, look.playRateMin, look.playRateMax);
    if (std::fabs(rate - look.playRate) > kRateEpsilon && animation.SetSpeed(handle, rate))
        look.playRate = rate;

    // ---- 上体の傾き・裾と袖のなびき（加速で動くばね。止まると揺れ戻る）
    const float forward = riding ? 0.0f : localAccel.z;
    const float left = riding ? 0.0f : localAccel.x;
    StepSpring(look.lean, std::clamp(look.leanPerAccel * forward, -look.leanMax, look.leanMax), look.leanFrequency,
               look.leanDamping, dt);
    StepSpring(look.bank, std::clamp(-look.bankPerAccel * left, -look.bankMax, look.bankMax), look.leanFrequency,
               look.leanDamping, dt);
    StepSpring(look.skirtPitch, std::clamp(look.skirtGain * forward, -look.skirtMax, look.skirtMax),
               look.skirtFrequency, look.skirtDamping, dt);
    StepSpring(look.skirtRoll, std::clamp(-look.skirtGain * left, -look.skirtMax, look.skirtMax), look.skirtFrequency,
               look.skirtDamping, dt);
    StepSpring(look.sleevePitch, std::clamp(look.sleeveGain * forward, -look.sleeveMax, look.sleeveMax),
               look.sleeveFrequency, look.sleeveDamping, dt);
    StepSpring(look.sleeveRoll, std::clamp(-look.sleeveGain * left, -look.sleeveMax, look.sleeveMax),
               look.sleeveFrequency, look.sleeveDamping, dt);

    const float spineShare = 1.0f - look.chestShare;
    ApplyModelRotation(animation, handle, kSpine,
                       PitchRoll(look.lean.angle * spineShare, look.bank.angle * spineShare));
    ApplyModelRotation(animation, handle, kChest,
                       PitchRoll(look.lean.angle * look.chestShare, look.bank.angle * look.chestShare));
    const Quat skirt = PitchRoll(look.skirtPitch.angle, look.skirtRoll.angle);
    const Quat skirtTip =
        PitchRoll(look.skirtPitch.angle * look.skirtTipShare, look.skirtRoll.angle * look.skirtTipShare);
    for (std::string_view node : kSkirtTop)
        ApplyModelRotation(animation, handle, node, skirt);
    for (std::string_view node : kSkirtTip)
        ApplyModelRotation(animation, handle, node, skirtTip);
    const Quat sleeve = PitchRoll(look.sleevePitch.angle, look.sleeveRoll.angle);
    for (std::string_view node : kSleeves)
        ApplyModelRotation(animation, handle, node, sleeve);

    if (look.traceEveryFrames > 0 && ++look.traceCounter >= look.traceEveryFrames) {
        look.traceCounter = 0;
        char message[256]{};
        std::snprintf(message, sizeof(message),
                      "[PlayerLook] clip=%s rate=%.2f speed=%.2f accelF=%.2f accelL=%.2f lean=%.1f bank=%.1f "
                      "skirt=%.1f/%.1f sleeve=%.1f",
                      look.playing.c_str(), look.playRate, speed, forward, left, look.lean.angle, look.bank.angle,
                      look.skirtPitch.angle, look.skirtRoll.angle, look.sleevePitch.angle);
        HIKARI::WriteProjectLog(HIKARI::GameProjectLogLevel::Info, "PlayerLook", message);
    }
}

} // namespace

void PlayerLookSystem::LateUpdate(HIKARI::WorldView& world, float dt) {
    const float step = std::clamp(dt, 0.0f, 0.1f);
    ComponentLookup::ForEachGame<PlayerLook>([&](HIKARI::ObjectView object, PlayerLook& look) {
        if (!look.enabled || !look.bodyObject.IsAlive())
            return;
        ComponentLookup::ForEachOnObject<Player>(
            object, [&](HIKARI::ObjectView, Player& player) { Step(world, object, look, player, step); });
    });
}

} // namespace Project_TD2_2
