#include "BossAnimFlinch.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>

#include "HIKARI/Project/ActionViews.h"
#include "BossAnimBody.h"
#include "BossBodyComponent.h"
#include "../Boss/BossComponent.h"
#include "../Boss/BossMath.h"
#include "../Boss/BossPose.h"
#include "../Common/GameLog.h"

namespace Project_TD2_2 {
namespace {

using BossMath::Quat;
using BossMath::Vec3;

constexpr float kTau = 6.28318530718f;
constexpr float kRadiansPerDegree = kTau / 360.0f;
// ばねを進める刻みの上限（秒。描画のフレームが長い時も発散させない）。
constexpr float kSpringStep = 1.0f / 240.0f;
// 角度も速さもこれより小さければ、止まったとみなして、骨に足した回転を外す（度・度/秒）。
constexpr float kRestDegrees = 0.02f;
constexpr float kRestSpeed = 0.5f;
// 体ごと押される分（m）を、同じ細かさで止まったと見るための倍率（1 m を 100 と数える＝0.2 mm・5 mm/秒）。
constexpr float kRestScalePerMeter = 100.0f;
// 模型の空間の軸：左・上・前。
constexpr Vec3 kLeft{1.0f, 0.0f, 0.0f};
constexpr Vec3 kUp{0.0f, 1.0f, 0.0f};
constexpr Vec3 kForward{0.0f, 0.0f, 1.0f};

Quat AxisAngle(Vec3 axis, float radians) {
    const float half = radians * 0.5f;
    const float s = std::sin(half);
    return {axis.x * s, axis.y * s, axis.z * s, std::cos(half)};
}

// 0 へ戻るばね（hz は固有の振動数、damping は減衰比。1 で揺り戻さない）。
void StepSpring(BossFlinchSpring& spring, float hz, float damping, float dt) {
    const float w = kTau * std::max(0.05f, hz);
    for (float left = dt; left > 0.0f; left -= kSpringStep) {
        const float h = std::min(left, kSpringStep);
        spring.velocity += (-w * w * spring.angle - 2.0f * damping * w * spring.velocity) * h;
        spring.angle += spring.velocity * h;
    }
}

// 止まっているばねを、いちばん倒れた時に peak（度）になるよう弾く速さ（度/秒）。
float KickSpeed(float peak, float hz, float damping) {
    const float w = kTau * std::max(0.05f, hz);
    const float z = std::clamp(damping, 0.05f, 1.0f);
    // 減衰振動の初めの山の高さ = 速さ / w × exp(−z × φ / √(1 − z²))、φ = atan(√(1 − z²) / z)。z が 1 なら 1 / e。
    float gain = 1.0f / 2.718281828f;
    if (z < 0.999f) {
        const float root = std::sqrt(1.0f - z * z);
        gain = std::exp(-z * std::atan2(root, z) / root);
    }
    return peak * w / gain;
}

bool Resting(const BossFlinchSpring& spring) {
    return std::fabs(spring.angle) < kRestDegrees && std::fabs(spring.velocity) < kRestSpeed;
}

// 前後・左右の倒れを、合わせて limit（度）までに収める。
void Limit(BossFlinchSpring& pitch, BossFlinchSpring& bank, float limit) {
    const float size = std::sqrt(pitch.angle * pitch.angle + bank.angle * bank.angle);
    if (size <= limit || size <= 0.0f)
        return;
    const float scale = limit / size;
    pitch.angle *= scale;
    bank.angle *= scale;
    // 上限へ当たった後は、外へ向かう速さを残さない（上限に張り付いたまま戻らないのを防ぐ）。
    if (pitch.angle * pitch.velocity > 0.0f)
        pitch.velocity = 0.0f;
    if (bank.angle * bank.velocity > 0.0f)
        bank.velocity = 0.0f;
}

// 模型の空間の回転（前後の倒れ・左右の倒れ・ねじり。度）。
Quat ModelRotation(float pitch, float bank, float twist) {
    return BossMath::Multiply(
        AxisAngle(kUp, twist * kRadiansPerDegree),
        BossMath::Multiply(AxisAngle(kLeft, pitch * kRadiansPerDegree), AxisAngle(kForward, bank * kRadiansPerDegree)));
}

// 模型の空間の回転を、骨のいまの向きで、その骨の節点の局所の足し分へ直して渡す。
void ApplyModelRotation(const HIKARI::AnimationView& animation, uint64_t handle, const std::string& node,
                        Quat rotation) {
    HIKARI::GameProjectTransform pose{};
    if (node.empty() ||
        !animation.GetSocketTransform(handle, node, HIKARI::GameProjectAnimationSocketSpace::Local, pose))
        return;
    HIKARI::GameProjectTransform offset{};
    offset.rotation =
        BossMath::Multiply(BossMath::Multiply(BossMath::Conjugate(pose.rotation), rotation), pose.rotation);
    offset.scale = {1.0f, 1.0f, 1.0f};
    (void)animation.SetNodeLocalTransformOffset(handle, node, offset);
}

// 新しい命中を、ばねを弾く速さへ直して足す。
void TakeHits(const Boss& boss, const BossBody& look, BossAnimBodyState& state) {
    BossFlinchState& flinch = state.flinch;
    if (!flinch.primed) {
        // 体を作り直した時などに、それまでの命中を新しい命中と読まない。
        flinch.seenHits = boss.hitShakeCount;
        flinch.primed = true;
        return;
    }
    if (flinch.seenHits == boss.hitShakeCount)
        return;
    flinch.seenHits = boss.hitShakeCount;
    const float peak = std::max(0.0f, look.animFlinchDegrees);
    const float shove = std::max(0.0f, look.animFlinchPush);
    if (!(peak > 0.0f || shove > 0.0f) || boss.state == BossState::Dead || state.cinematicLayered)
        return;
    // 弱い弾（遠くで弱まった弾）は小さく、強い弾（火弾）は大きく。技の前隙・攻撃の間は、技の姿を崩しすぎない割合に落とす
    // （戻り＝後隙の間は、待機と同じ大きさ：隙に当てた手応えを弱めない）。
    const bool committed = boss.state == BossState::Act && boss.phase != BossActPhase::Post;
    const float weight = std::clamp(boss.hitShakeDamage / std::max(1.0f, look.animFlinchFullDamage),
                                    look.animFlinchMinScale, look.animFlinchMaxScale) *
                         (committed ? std::clamp(look.animFlinchMoveShare, 0.0f, 1.0f) : 1.0f);
    // 押された向きを体の向き（左・上・前）へ。水平の成分が無い時は、前から押されたとみなす。
    Vec3 push = BossMath::RotateY(boss.hitShakeDirection, -BossPose::BodyYaw(boss));
    push.y = 0.0f;
    const float flat = BossMath::Length(push);
    push = flat > 0.05f ? BossMath::Mul(push, 1.0f / flat) : Vec3{0.0f, 0.0f, -1.0f};
    const float body = KickSpeed(peak * weight, look.animFlinchFrequency, look.animFlinchDamping);
    const float head = KickSpeed(peak * weight * std::max(0.0f, look.animFlinchHeadShare), look.animFlinchHeadFrequency,
                                 look.animFlinchDamping);
    // 前（+Z）へ押されると前へ倒れ（左の軸の回りに正）、左（+X）へ押されると左へ倒れる（前の軸の回りに負）。
    flinch.pitch.velocity += body * push.z;
    flinch.bank.velocity -= body * push.x;
    flinch.headPitch.velocity += head * push.z;
    flinch.headBank.velocity -= head * push.x;
    // ねじりは、当たるたびに左右を替える（同じ形の揺れが続かない）。
    flinch.twistSide = !flinch.twistSide;
    flinch.twist.velocity += body * std::max(0.0f, look.animFlinchTwistShare) * (flinch.twistSide ? 1.0f : -1.0f);
    // 体ごと、押された向きへずれて戻る。
    const float slide = KickSpeed(shove * weight, look.animFlinchFrequency, look.animFlinchDamping);
    flinch.pushLeft.velocity += slide * push.x;
    flinch.pushForward.velocity += slide * push.z;
    GameLog::InfoBounded<200>("Boss", "[AnimBody] Flinch tick=%llu weight=%.2f push=(%.2f,%.2f) state=%d",
                              static_cast<unsigned long long>(boss.tick), static_cast<double>(weight),
                              static_cast<double>(push.x), static_cast<double>(push.z), static_cast<int>(boss.state));
}

} // namespace

void BossAnimFlinch::Step(const HIKARI::AnimationView& animation, uint64_t handle, const Boss& boss,
                          const BossBody& look, BossAnimBodyState& state, float seconds) {
    BossFlinchState& flinch = state.flinch;
    TakeHits(boss, look, state);
    const float dt = std::clamp(seconds, 0.0f, 0.1f);
    const float damping = std::clamp(look.animFlinchDamping, 0.05f, 2.0f);
    StepSpring(flinch.pitch, look.animFlinchFrequency, damping, dt);
    StepSpring(flinch.bank, look.animFlinchFrequency, damping, dt);
    StepSpring(flinch.twist, look.animFlinchFrequency, damping, dt);
    StepSpring(flinch.headPitch, look.animFlinchHeadFrequency, damping, dt);
    StepSpring(flinch.headBank, look.animFlinchHeadFrequency, damping, dt);
    StepSpring(flinch.pushLeft, look.animFlinchFrequency, damping, dt);
    StepSpring(flinch.pushForward, look.animFlinchFrequency, damping, dt);
    const float limit = std::max(0.0f, look.animFlinchMaxDegrees);
    Limit(flinch.pitch, flinch.bank, limit);
    Limit(flinch.headPitch, flinch.headBank, limit);
    Limit(flinch.pushLeft, flinch.pushForward, std::max(0.0f, look.animFlinchMaxPush));
    flinch.twist.angle = std::clamp(flinch.twist.angle, -limit, limit);
    // 押される分は m なので、止まったと見る細かさを角度（度）と同じ数で比べてよいよう、cm に直して見る。
    BossFlinchSpring slideLeft = flinch.pushLeft, slideForward = flinch.pushForward;
    slideLeft.angle *= kRestScalePerMeter;
    slideLeft.velocity *= kRestScalePerMeter;
    slideForward.angle *= kRestScalePerMeter;
    slideForward.velocity *= kRestScalePerMeter;
    if (Resting(flinch.pitch) && Resting(flinch.bank) && Resting(flinch.twist) && Resting(flinch.headPitch) &&
        Resting(flinch.headBank) && Resting(slideLeft) && Resting(slideForward)) {
        if (flinch.applied)
            Clear(animation, handle, look, state);
        return;
    }
    // 胴の倒れは背骨の 3 本に分け（上ほど大きく）、頭は遅れて振れる分を頭の骨に足す。
    const std::array<std::pair<const std::string*, float>, 3> spine{
        {{&look.animFlinchLowerNode, 0.3f}, {&look.animFlinchMiddleNode, 0.3f}, {&look.animFlinchUpperNode, 0.4f}}};
    for (const auto& [node, share] : spine)
        ApplyModelRotation(
            animation, handle, *node,
            ModelRotation(flinch.pitch.angle * share, flinch.bank.angle * share, flinch.twist.angle * share));
    ApplyModelRotation(animation, handle, look.animFlinchHeadNode,
                       ModelRotation(flinch.headPitch.angle, flinch.headBank.angle, 0.0f));
    // 腰の骨の親は模型の根（向き・大きさは模型のまま）なので、模型の空間のずれをそのまま足す。体の大きさの倍率の分だけ
    // 模型の空間では小さくする。
    if (!look.animFlinchRootNode.empty()) {
        const float scale = 1.0f / std::max(0.01f, state.placed.scale.x);
        HIKARI::GameProjectTransform offset{};
        offset.position = {flinch.pushLeft.angle * scale, 0.0f, flinch.pushForward.angle * scale};
        offset.scale = {1.0f, 1.0f, 1.0f};
        (void)animation.SetNodeParentLocalTransformOffset(handle, look.animFlinchRootNode, offset);
    }
    flinch.applied = true;
}

void BossAnimFlinch::Clear(const HIKARI::AnimationView& animation, uint64_t handle, const BossBody& look,
                           BossAnimBodyState& state) {
    BossFlinchState& flinch = state.flinch;
    for (const std::string* node : {&look.animFlinchLowerNode, &look.animFlinchMiddleNode, &look.animFlinchUpperNode,
                                    &look.animFlinchHeadNode, &look.animFlinchRootNode})
        if (!node->empty())
            (void)animation.ClearNodeLocalTransformOffset(handle, *node);
    flinch.pitch = {};
    flinch.bank = {};
    flinch.twist = {};
    flinch.headPitch = {};
    flinch.headBank = {};
    flinch.pushLeft = {};
    flinch.pushForward = {};
    flinch.applied = false;
}

} // namespace Project_TD2_2
