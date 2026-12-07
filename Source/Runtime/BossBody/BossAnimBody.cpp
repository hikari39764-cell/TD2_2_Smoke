#include "BossAnimBody.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Project/ActionViews.h"
#include "BossAnimFlinch.h"
#include "BossAnimHitReact.h"
#include "BossAnimRecovery.h"
#include "BossBodyComponent.h"
#include "BossBodyMath.h"
#include "BossBodyModel.h"
#include "BossBodyRig.h"
#include "../Boss/BossComponent.h"
#include "../Boss/BossFrame.h"
#include "../Common/GameLog.h"
#include "../Boss/BossMath.h"
#include "../Boss/BossPierce.h"
#include "../Boss/BossPose.h"
#include "../Boss/BossRules.h"
#include "../Boss/BossSpinCombo.h"
#include "../Common/FixedTick.h"

namespace Project_TD2_2 {

using BossMath::YawRotation;

namespace {

using BossMath::Nlerp;
using BossMath::Quat;
using BossMath::Vec3;

using BossBodyModel::kSkeletonRoot;
constexpr Quat kSwordAxes = BossBodyModel::kSwordOffset.rotation;

// 袖口は、前腕の骨から手の骨へこの割合の所。
constexpr float kCuffAlong = 0.75f;
constexpr float kSecondsPerFrame = FixedTick::Seconds(1);
// 刀の動きの指紋：FNV-1a の初めの値と掛ける数、丸める細かさ（位置は mm、回転は 1/10000）。
constexpr uint32_t kFingerprintBasis = 2166136261u;
constexpr uint32_t kFingerprintPrime = 16777619u;
constexpr float kFingerprintPositionScale = 1000.0f;
constexpr float kFingerprintRotationScale = 10000.0f;

// 技の規則の時計（BossPose::MoveFrame）。描画のフレームで F の間を補間する呼び手のため、float で返す。
// 貫通の型で駆ける間・回転連撃の型の時計を速さを変えて進める間は、まだ F に満たない端数も足す（呼び手は描画の
// 補間に AlphaFrames を使う）。
float MoveElapsed(const Boss& boss, const BossMove& move) {
    return static_cast<float>(BossPose::MoveFrame(boss, move)) + BossPierce::ClockFraction(boss) +
           BossSpinCombo::ClockFraction(boss);
}

// 描画のフレームの補間（0〜1。次の tick までの割合）を、技の時計の F に直す。
float AlphaFrames(const Boss& boss, float alpha) {
    return std::clamp(alpha, 0.0f, 1.0f) * BossPierce::ClockRate(boss) * BossSpinCombo::ClockRate(boss);
}

const BossClipSwordTrack* TrackOf(const Boss& boss, const std::string& clip) {
    for (const BossClipSwordTrack& track : boss.clipSwords.tracks) {
        if (track.clip == clip)
            return &track;
    }
    return nullptr;
}

using BossBodyMath::CurrentMove;

// クリップの刀の骨（模型の空間）の、規則の時計の frame F の所（F の間は補間）。
struct ClipSword {
    Vec3 position{};
    Quat rotation{0.0f, 0.0f, 0.0f, 1.0f};
    Vec3 leftHand{};
};

ClipSword SampleTrack(const BossClipSwordTrack& track, float frame) {
    const size_t count = track.swordPosition.size();
    const float f = std::clamp(frame, 0.0f, static_cast<float>(count - 1));
    const size_t i = std::min(count - 1, static_cast<size_t>(f));
    const size_t j = std::min(count - 1, i + 1);
    const float t = f - static_cast<float>(i);
    return {BossMath::Lerp(track.swordPosition[i], track.swordPosition[j], t),
            Nlerp(track.swordRotation[i], track.swordRotation[j], t),
            BossMath::Lerp(track.leftHand[i], track.leftHand[j], t)};
}

// 刀身の向き（模型の空間。剣先へ。長さ 1）。
Vec3 BladeDirection(Quat rotation) {
    return BossMath::Normalize(BossMath::Rotate(BossMath::Multiply(rotation, kSwordAxes), {0.0f, 0.0f, 1.0f}));
}

// 見えている骨格の骨（世界）。骨は模型の空間で読み（このフレームに描く姿。LateUpdate では、エンジンの動画がこのフレームの
// Update で、前のフレームに頼んだ層の時刻から作った姿が読める）、いまの置き場所（足元・向き・大きさ）を掛ける：体が
// 動く・回る時に 1 フレーム遅れて跳ばない。
struct Bones {
    HIKARI::GameProjectTransform chest, head, sword, rightArm, rightFore, rightHand, leftArm, leftFore, leftHand;
};

bool ReadBodySockets(const HIKARI::AnimationView& animation, uint64_t handle, const Boss& settings,
                     const HIKARI::GameProjectTransform& placed, Bones& out) {
    const auto read = [&](std::string_view name, HIKARI::GameProjectTransform& bone) {
        HIKARI::GameProjectTransform local{};
        if (!animation.GetSocketTransform(handle, name, HIKARI::GameProjectAnimationSocketSpace::Local, local))
            return false;
        bone.position = BossMath::Add(placed.position,
                                      BossMath::Rotate(placed.rotation, BossMath::Mul(local.position, placed.scale.x)));
        bone.rotation = BossMath::Multiply(placed.rotation, local.rotation);
        bone.scale = placed.scale;
        return true;
    };
    return read("Spine2", out.chest) && read("Head", out.head) && read(settings.animBodySwordNode, out.sword) &&
           read("RightArm", out.rightArm) && read("RightForeArm", out.rightFore) && read("RightHand", out.rightHand) &&
           read("LeftArm", out.leftArm) && read("LeftForeArm", out.leftFore) &&
           read(settings.animBodyLeftHandNode, out.leftHand);
}

void Put(BossBodyPlacement& placement, Vec3 position, Quat rotation) {
    placement.position = position;
    placement.rotation = rotation;
}

// 体に付く効果の置き場所を骨から（大きさは BossBodyRig::Base のまま。効果の大きさが変わらない）。
void PoseFromBones(const Bones& b, BossBodyPose& pose) {
    Put(pose.sword, b.sword.position, BossMath::Multiply(b.sword.rotation, kSwordAxes));
    BossBodyModel::Attach(pose.head, b.head, BossBodyModel::kHelmOffset);
    Put(pose.torso,
        BossMath::Add(b.chest.position, BossMath::Rotate(b.chest.rotation, BossBodyModel::kTorsoOffset.position)),
        b.chest.rotation);
    Put(pose.rightHand, b.rightHand.position, b.rightHand.rotation);
    Put(pose.leftHand, b.leftHand.position, b.leftHand.rotation);
    Put(pose.rightCuff, BossMath::Lerp(b.rightFore.position, b.rightHand.position, kCuffAlong), b.rightFore.rotation);
    Put(pose.leftCuff, BossMath::Lerp(b.leftFore.position, b.leftHand.position, kCuffAlong), b.leftFore.rotation);
    Put(pose.sode[0], b.rightArm.position, b.rightArm.rotation);
    Put(pose.sode[1], b.leftArm.position, b.leftArm.rotation);
}

// 待機のクリップの始め（時刻 0）の刀の骨を、まだ読んでいなければ 1 度だけ読む（模型の空間）。固定 tick の
// 中で読むので、規則の剣の構えが描画のフレームに頼らない。
void PrepareIdleSword(HIKARI::WorldView& world, Boss& boss, std::string_view carryBone) {
    const Boss& settings = boss;
    BossClipSwords& state = boss.clipSwords;
    if (state.idleReady || state.idleFailed || settings.animBodyIdleClip.empty())
        return;
    const HIKARI::ObjectView object = world.FindObject(HIKARI::Extend::HandleOf(settings.animBodyObject));
    const HIKARI::AnimationView animation = world.GetAnimation();
    if (!object.IsValid() || !animation.IsValid())
        return;
    // 担いだ刀の偏移（見た目だけ）は、規則の刀を読む前に外す（BossAnimBody::PrepareSword の約束）。
    if (!carryBone.empty())
        (void)animation.ClearNodeLocalTransformOffset(object.GetHandle().value, carryBone);
    const std::array<std::string_view, 1> names{settings.animBodySwordNode};
    HIKARI::GameProjectTransform out{};
    if (!animation.SampleSocketTransformsAtTime(object.GetHandle().value, settings.animBodyIdleClip, 0.0f, 0u,
                                                names.data(), static_cast<uint32_t>(names.size()),
                                                HIKARI::GameProjectAnimationSocketSpace::Local, &out)) {
        state.idleFailed = true;
        GameLog::WarnBounded<256>(
            "Boss", "[AnimBody] 待機のクリップ「%s」の刀の骨（%s）を読めません。技の外の規則の剣は休めの構えにします",
            settings.animBodyIdleClip.c_str(), settings.animBodySwordNode.c_str());
        return;
    }
    state.idlePosition = out.position;
    state.idleRotation = out.rotation;
    state.idleReady = true;
    GameLog::InfoBounded<200>("Boss", "[AnimBody] IdleSword %s grip=(%.2f,%.2f,%.2f)",
                              settings.animBodyIdleClip.c_str(), static_cast<double>(out.position.x),
                              static_cast<double>(out.position.y), static_cast<double>(out.position.z));
}

// 担いだ刀を兜から逃がす回転：骨の局所の X・Y・Z の度（X の回転・Y の回転・Z の回転をこの順に重ねる）に、
// 掛け具合 weight を掛けたもの。
Quat CarryRotation(const HIKARI::Vec3& degrees, float weight) {
    const auto axis = [weight](float x, float y, float z, float angle) {
        const float half = angle * weight * VectorMath::kRadiansPerDegree * 0.5f;
        const float s = std::sin(half);
        return Quat{x * s, y * s, z * s, std::cos(half)};
    };
    return BossMath::Multiply(BossMath::Multiply(axis(1.0f, 0.0f, 0.0f, degrees.x), axis(0.0f, 1.0f, 0.0f, degrees.y)),
                              axis(0.0f, 0.0f, 1.0f, degrees.z));
}

// 担いだ刀を兜から逃がす：動かす骨が、待機のクリップの始め（刀を肩に担いだ姿）の所の近くにある間だけ、骨に
// 回転を足す（振っている間は掛けない＝動きを捕まえた刀の道を変えない）。骨の所は前に描いた姿から読む（骨自身の回転は
// 自分の所を動かさないので、掛けた偏移で掛け具合が揺れない）。見た目だけ：規則の刀は PrepareSword が偏移を外して読む。
void StepCarry(const HIKARI::AnimationView& animation, uint64_t handle, const Boss& settings, BossBody& look,
               float seconds) {
    BossAnimBodyState& state = look.anim;
    const HIKARI::Vec3& degrees = look.animCarryRotation;
    if (look.animCarryBone.empty() || (degrees.x == 0.0f && degrees.y == 0.0f && degrees.z == 0.0f)) {
        if (state.carryApplied && !look.animCarryBone.empty())
            (void)animation.ClearNodeLocalTransformOffset(handle, look.animCarryBone);
        state.carryApplied = false;
        state.carryWeight = 0.0f;
        return;
    }
    if (!state.carryRestReady && !state.carryRestFailed && !settings.animBodyIdleClip.empty()) {
        const std::array<std::string_view, 1> names{look.animCarryBone};
        HIKARI::GameProjectTransform rest{};
        state.carryRestReady = animation.SampleSocketTransformsAtTime(
            handle, settings.animBodyIdleClip, 0.0f, 0u, names.data(), static_cast<uint32_t>(names.size()),
            HIKARI::GameProjectAnimationSocketSpace::Local, &rest);
        state.carryRestFailed = !state.carryRestReady;
        state.carryRest = rest.position;
        if (state.carryRestFailed) {
            GameLog::WarnBounded<256>("Boss", "[AnimBody] 担いだ刀を逃がす骨（%s）を待機のクリップから読めません",
                                      look.animCarryBone.c_str());
        }
    }
    float wanted = 0.0f;
    HIKARI::GameProjectTransform now{};
    if (state.carryRestReady &&
        animation.GetSocketTransform(handle, look.animCarryBone, HIKARI::GameProjectAnimationSocketSpace::Local, now)) {
        const float distance = BossMath::Length(BossMath::Sub(now.position, state.carryRest));
        wanted = 1.0f - BossMath::Smooth(std::clamp((distance - look.animCarryNear) /
                                                        std::max(1.0e-3f, look.animCarryFar - look.animCarryNear),
                                                    0.0f, 1.0f));
    }
    const float k =
        look.animCarrySeconds > 0.0f ? 1.0f - std::exp(-std::max(0.0f, seconds) / look.animCarrySeconds) : 1.0f;
    state.carryWeight += (wanted - state.carryWeight) * k;
    HIKARI::GameProjectTransform offset{};
    offset.rotation = CarryRotation(degrees, state.carryWeight);
    offset.scale = {1.0f, 1.0f, 1.0f};
    const bool applied = animation.SetNodeLocalTransformOffset(handle, look.animCarryBone, offset);
    if (applied && !state.carryApplied) {
        GameLog::InfoBounded<200>("Boss", "[AnimBody] CarryOffset bone=%s rotation=(%.1f,%.1f,%.1f) weight=%.2f",
                                  look.animCarryBone.c_str(), static_cast<double>(degrees.x),
                                  static_cast<double>(degrees.y), static_cast<double>(degrees.z),
                                  static_cast<double>(state.carryWeight));
    }
    state.carryApplied = applied || state.carryApplied;
}

void ReleaseCinematic(const HIKARI::AnimationView& animation, uint64_t handle, BossAnimBodyState& state,
                      bool cinematic) {
    if (!cinematic && state.cinematicLayered) {
        // 演出のクリップを外す：最後の姿は待機の姿にそろえてあるので、短く混ぜて待機へ戻す。
        (void)animation.ClearMaskedPoseLayer(handle, std::max(0.0f, state.cinematicBlendOut));
        state.cinematicLayered = false;
        state.layerClip.clear();
    }
}

const std::string* ChooseClip(const BossAnimBodyState& state, const BossMove* move, bool cinematic) {
    if (cinematic)
        return &state.cinematicClip;
    if (move != nullptr && !move->clip.empty() && move->clip != state.failedClip)
        return &move->clip;
    return nullptr;
}

void ClearMoveLayer(const HIKARI::AnimationView& animation, uint64_t handle, const Boss& settings,
                    BossAnimBodyState& state, float seconds) {
    if (!state.layerClip.empty())
        BossAnimRecovery::Begin(animation, handle, settings, state);
    BossAnimRecovery::StepRelease(animation, handle, kSkeletonRoot, state, seconds);
    state.layerWeight = 0.0f;
}

bool FailClip(HIKARI::ObjectView object, BossAnimBodyState& state, const std::string& clip) {
    // 流せないクリップは、骨格の体を隠す（初期の姿の体を見せない）。
    if (state.failedClip != clip) {
        state.failedClip = clip;
        GameLog::WarnBounded<256>("Boss", "[AnimBody] クリップ「%s」を流せません（模型にその名前のクリップが無い）",
                                  clip.c_str());
    }
    BossBodyModel::HideAll(object, state.shown);
    return false;
}

bool EnsureBaseClip(const HIKARI::AnimationView& animation, HIKARI::ObjectView object, uint64_t handle,
                    const Boss& settings, BossAnimBodyState& state, bool idle, const std::string* moveClip,
                    bool& startedNow) {
    // 収めのクリップを下の層で流している間は待機へ替えない（終わりで BossAnimRecovery が待機へ混ぜる）。
    if (idle && state.recoverClip.empty() && state.playing != settings.animBodyIdleClip) {
        if (!animation.CrossFade(handle, settings.animBodyIdleClip, settings.animBodyBlendSeconds, 1u, 1u))
            return FailClip(object, state, settings.animBodyIdleClip);
        state.playing = settings.animBodyIdleClip;
        startedNow = true;
    }
    if (moveClip != nullptr) {
        // 下の層に流せるクリップが無いと、動画の部品は骨格の初期の姿のままで、上の層も効かない。
        // 待機のクリップが無い時は、技のクリップを下の層に置いて止めておく（姿は上の層が時刻で決める）。
        if (!idle && state.playing != *moveClip) {
            if (!animation.Play(handle, *moveClip, 0u, 1u))
                return FailClip(object, state, *moveClip);
            (void)animation.Pause(handle);
            state.playing = *moveClip;
            startedNow = true;
        }
    }
    return true;
}

bool ApplyMoveLayer(const HIKARI::AnimationView& animation, HIKARI::ObjectView object, uint64_t handle,
                    const Boss& boss, BossAnimBodyState& state, const BossMove* move, const std::string& moveClip,
                    bool cinematic, bool idle, float alpha) {
    const Boss& settings = boss;
    float normalized = std::clamp(state.cinematicNormalized, 0.0f, 1.0f);
    float weight = 1.0f;
    if (!cinematic) {
        const float length =
            static_cast<float>(move->clipFrames > 0 ? move->clipFrames : move->pre + move->act + move->post);
        const float elapsed = MoveElapsed(boss, *move) + AlphaFrames(boss, alpha);
        normalized = std::clamp(elapsed / std::max(1.0f, length), 0.0f, 1.0f);
        // 層を外した後（下の層が収め・待機の姿）に重ね始める時は、重みを混ぜる長さで 0 から上げる（技の始めの姿へ
        // 跳ばない。収めの途中なら、収めている体から技へ混ざる）。技から技へ続く時は 1 のまま（層は 1 つなので、
        // 前の技の姿を混ぜる元に残せない）。下ろしている途中の層は、新しいクリップで置き直すと消える。
        if (state.layerClip != moveClip) {
            BossAnimRecovery::CancelRelease(state);
            state.layerFromIdle = idle && state.layerClip.empty();
        }
        state.layerNormalized = normalized;
        state.layerFrames = static_cast<int>(length);
        const float blendFrames = std::max(1.0f, settings.animBodyBlendSeconds * FixedTick::kPerSecond);
        weight = state.layerFromIdle ? BossMath::Smooth(elapsed / blendFrames) : 1.0f;
    } else {
        // 演出はカットで入るので、混ぜずに初めから全身をクリップの姿にする。
        state.layerFromIdle = false;
        state.layerFrames = 0;
    }
    state.layerWeight = weight;
    // 時刻を指定する層は毎フレーム置き直すので、混ぜる長さは 0（0 より大きいと置き直すたびに混ぜ始めから
    // やり直し、重みが上がらず骨格の初期の姿＝T ポーズになる。登場の役者と同じ）。重みは毎フレームここで決める。
    if (!animation.SetMaskedPoseLayer(handle, moveClip, kSkeletonRoot, normalized, weight, 0.0f))
        return FailClip(object, state, moveClip);
    if (state.layerClip != moveClip) {
        HIKARI::GameProjectAnimationState animator{};
        const bool read = animation.GetState(handle, animator);
        GameLog::InfoBounded<256>(
            "Boss", "[AnimBody] MoveClip %s frames=%d move=%s state=%d valid=%d duration=%.2f weight=%.2f base=%s",
            moveClip.c_str(), move != nullptr ? move->clipFrames : 0,
            move != nullptr ? move->name.c_str() : "(cinematic)", static_cast<int>(read),
            static_cast<int>(animator.valid), static_cast<double>(animator.durationSeconds),
            static_cast<double>(animator.transitionWeight), state.playing.c_str());
    }
    state.layerClip = moveClip;
    state.cinematicLayered = cinematic;
    return true;
}

void PlaceBody(HIKARI::ObjectView object, const Boss& boss, BossAnimBodyState& state,
               const HIKARI::GameProjectTransform& body) {
    // ボスの足元（体の中心から体の高さの半分だけ下）と向きに置く。傾き・揺れは骨格の動画が受け持つ。
    HIKARI::GameProjectTransform placed{};
    placed.position = {body.position.x, body.position.y - boss.bodyHalfHeight * body.scale.y, body.position.z};
    placed.rotation = YawRotation(BossPose::BodyYaw(boss));
    placed.scale = {boss.animBodyScale, boss.animBodyScale, boss.animBodyScale};
    (void)object.SetWorldTransform(placed);
    state.placed = placed;
    state.active = true;
}

bool ReadSwordTrack(const HIKARI::AnimationView& animation, uint64_t handle, const BossMove& move,
                    const std::array<std::string_view, 2>& names, BossClipSwordTrack& track) {
    track.clip = move.clip;
    const size_t count = static_cast<size_t>(move.clipFrames) + 1u;
    track.swordPosition.reserve(count);
    track.swordRotation.reserve(count);
    track.leftHand.reserve(count);
    bool ok = true;
    for (size_t f = 0; f < count && ok; ++f) {
        // 模型の空間（Local。節点の全体の行列）で読む。体の置き場所（足元・向き・大きさ）は使う時に掛ける。
        std::array<HIKARI::GameProjectTransform, 2> out{};
        ok = animation.SampleSocketTransformsAtTime(handle, move.clip, static_cast<float>(f) * kSecondsPerFrame, 0u,
                                                    names.data(), static_cast<uint32_t>(names.size()),
                                                    HIKARI::GameProjectAnimationSocketSpace::Local, out.data());
        track.swordPosition.push_back(out[0].position);
        track.swordRotation.push_back(out[0].rotation);
        track.leftHand.push_back(out[1].position);
    }
    return ok;
}

} // namespace

bool BossAnimBody::Update(HIKARI::WorldView& world, const Boss& boss, BossBody& look,
                          const HIKARI::GameProjectTransform& body, float alpha, float seconds) {
    const Boss& settings = boss;
    BossAnimBodyState& state = look.anim;
    state.active = false;
    if (!settings.animBodyObject.IsAlive())
        return false;
    const HIKARI::ObjectView object = world.FindObject(HIKARI::Extend::HandleOf(settings.animBodyObject));
    const HIKARI::AnimationView animation = world.GetAnimation();
    if (!object.IsValid() || !animation.IsValid()) {
        if (!state.warned) {
            state.warned = true;
            BossLog::Warn(
                "[AnimBody] 骨格の体の物体が無いか、動画の機能（Animation）が切ってあります。骨格の体を使いません");
        }
        return false;
    }
    const uint64_t handle = object.GetHandle().value;
    const bool cinematic = !state.cinematicClip.empty() && state.cinematicClip != state.failedClip;
    ReleaseCinematic(animation, handle, state, cinematic);
    const BossMove* move = cinematic ? nullptr : CurrentMove(boss);
    const std::string* moveClip = ChooseClip(state, move, cinematic);
    // 待機の姿が、技や演出のクリップを重ねる下の層になる。
    const bool idle = !settings.animBodyIdleClip.empty() && settings.animBodyIdleClip != state.failedClip;
    if (moveClip == nullptr) {
        ClearMoveLayer(animation, handle, settings, state, seconds);
        if (!idle) {
            BossBodyModel::HideAll(object, state.shown);
            state.playing.clear();
            return false;
        }
    }
    // 受けの動きは収めのクリップと同じに下の層で流すので、待機の流し直しより前に始める。
    BossAnimHitReact::Step(animation, handle, boss, look, state, moveClip != nullptr);
    if (state.shown != 1)
        (void)animation.SetEvaluationEnabled(handle, 1u);
    bool startedNow = false;
    if (!EnsureBaseClip(animation, object, handle, settings, state, idle, moveClip, startedNow))
        return false;
    if (moveClip != nullptr &&
        !ApplyMoveLayer(animation, object, handle, boss, state, move, *moveClip, cinematic, idle, alpha))
        return false;
    BossAnimRecovery::StepBase(animation, handle, settings, state, seconds);
    // 隠した体を見せる前に、始めたクリップが次のフレームで評価されるのを待つ。
    if (startedNow && state.shown != 1) {
        BossBodyModel::HideAll(object, state.shown);
        return false;
    }
    BossBodyModel::ShowAll(object, state.shown);
    StepCarry(animation, handle, settings, look, seconds);
    BossAnimFlinch::Step(animation, handle, boss, look, state, seconds);
    PlaceBody(object, boss, state, body);
    return true;
}

void BossAnimBody::Stop(HIKARI::WorldView& world, const Boss& boss, BossBody& look) {
    BossAnimBodyState& state = look.anim;
    state.active = false;
    state.playing.clear();
    const bool releasing = !state.releaseClip.empty();
    BossAnimRecovery::Reset(state);
    if (!boss.animBodyObject.IsAlive())
        return;
    if (const HIKARI::ObjectView object = world.FindObject(HIKARI::Extend::HandleOf(boss.animBodyObject));
        object.IsValid()) {
        if ((!state.layerClip.empty() || releasing) && world.GetAnimation().IsValid())
            (void)world.GetAnimation().ClearMaskedPoseLayer(object.GetHandle().value, 0.0f);
        state.layerClip.clear();
        if (state.carryApplied && !look.animCarryBone.empty() && world.GetAnimation().IsValid())
            (void)world.GetAnimation().ClearNodeLocalTransformOffset(object.GetHandle().value, look.animCarryBone);
        state.carryApplied = false;
        if (state.flinch.applied && world.GetAnimation().IsValid())
            BossAnimFlinch::Clear(world.GetAnimation(), object.GetHandle().value, look, state);
        BossBodyModel::HideAll(object, state.shown);
    }
}

void BossAnimBody::Hold(HIKARI::WorldView& world, const Boss& boss, BossBody& look) {
    BossAnimBodyState& state = look.anim;
    state.active = false;
    if (!boss.animBodyObject.IsAlive())
        return;
    const HIKARI::ObjectView object = world.FindObject(HIKARI::Extend::HandleOf(boss.animBodyObject));
    const HIKARI::AnimationView animation = world.GetAnimation();
    if (!object.IsValid() || !animation.IsValid())
        return;
    const uint64_t handle = object.GetHandle().value;
    if (!state.layerClip.empty() || !state.releaseClip.empty()) {
        (void)animation.ClearMaskedPoseLayer(handle, 0.0f);
        state.layerClip.clear();
    }
    BossAnimRecovery::Reset(state);
    BossBodyModel::HideAll(object, state.shown);
    const std::string& idle = boss.animBodyIdleClip;
    if (idle.empty() || idle == state.failedClip || state.playing == idle)
        return;
    // 可視性とは別に、待機の姿を評価する。
    (void)animation.SetEvaluationEnabled(handle, 1u);
    if (animation.Play(handle, idle, 1u, 1u))
        state.playing = idle;
}

bool BossAnimBody::Showing(const BossBody* look) { return look != nullptr && look->anim.active; }

void BossAnimBody::PrepareSword(HIKARI::WorldView& world, Boss& boss, std::string_view carryBone) {
    const Boss& settings = boss;
    BossClipSwords& state = boss.clipSwords;
    if (!settings.animBodyClipSword || !settings.animBodyObject.IsAlive())
        return;
    PrepareIdleSword(world, boss, carryBone);
    // 読んでいないクリップ（表を読み直した時に増えたものも）。
    std::vector<const BossMove*> wanted;
    for (const BossMove& move : boss.table.GetMoves()) {
        if (move.clip.empty() || move.clipFrames <= 0 || TrackOf(boss, move.clip) != nullptr)
            continue;
        if (std::find(state.failed.begin(), state.failed.end(), move.clip) != state.failed.end())
            continue;
        bool listed = false;
        for (const BossMove* other : wanted)
            listed = listed || other->clip == move.clip;
        if (!listed)
            wanted.push_back(&move);
    }
    if (wanted.empty())
        return;
    const HIKARI::ObjectView object = world.FindObject(HIKARI::Extend::HandleOf(settings.animBodyObject));
    const HIKARI::AnimationView animation = world.GetAnimation();
    if (!object.IsValid() || !animation.IsValid())
        return;
    const uint64_t handle = object.GetHandle().value;
    // 担いだ刀の偏移（見た目だけ。）は、規則の刀を読む前に外す。次の描画のフレームに掛け直る。
    if (!carryBone.empty())
        (void)animation.ClearNodeLocalTransformOffset(handle, carryBone);
    const std::array<std::string_view, 2> names{settings.animBodySwordNode, settings.animBodyLeftHandNode};
    for (const BossMove* move : wanted) {
        BossClipSwordTrack track;
        const bool ok = ReadSwordTrack(animation, handle, *move, names, track);
        const size_t count = track.swordPosition.size();
        if (!ok) {
            state.failed.push_back(move->clip);
            GameLog::WarnBounded<320>(
                "Boss", "[AnimBody] クリップ「%s」の刀の骨（%s・%s）を読めません。この技は今までの構えの刀で当てます",
                move->clip.c_str(), settings.animBodySwordNode.c_str(), settings.animBodyLeftHandNode.c_str());
            continue;
        }
        track.fingerprint = SwordFingerprint(track);
        const Vec3 tip0 = BossMath::Add(track.swordPosition.front(),
                                        BossMath::Mul(BladeDirection(track.swordRotation.front()), boss.swordLength));
        GameLog::InfoBounded<320>(
            "Boss", "[AnimBody] SwordTrack %s frames=%zu grip0=(%.2f,%.2f,%.2f) tip0=(%.2f,%.2f,%.2f)",
            move->clip.c_str(), count, static_cast<double>(track.swordPosition.front().x),
            static_cast<double>(track.swordPosition.front().y), static_cast<double>(track.swordPosition.front().z),
            static_cast<double>(tip0.x), static_cast<double>(tip0.y), static_cast<double>(tip0.z));
        state.tracks.push_back(std::move(track));
    }
}

bool BossAnimBody::ClipMove(const Boss& boss, const BossMove& move) {
    return boss.animBodyClipSword && boss.animBodyObject.IsAlive() && !move.clip.empty() && move.clipFrames > 0 &&
           TrackOf(boss, move.clip) != nullptr;
}

uint32_t BossAnimBody::SwordFingerprint(const BossClipSwordTrack& track) {
    // FNV-1a（32 bit）。
    uint32_t hash = kFingerprintBasis;
    const auto mix = [&](float value, float scale) {
        const int64_t rounded = std::llround(static_cast<double>(value) * scale);
        for (int b = 0; b < 8; ++b) {
            hash ^= static_cast<uint32_t>((static_cast<uint64_t>(rounded) >> (b * 8)) & 0xFFu);
            hash *= kFingerprintPrime;
        }
    };
    for (size_t f = 0; f < track.swordPosition.size(); ++f) {
        const Vec3 p = track.swordPosition[f];
        const Quat q = track.swordRotation[f];
        mix(p.x, kFingerprintPositionScale);
        mix(p.y, kFingerprintPositionScale);
        mix(p.z, kFingerprintPositionScale);
        mix(q.x, kFingerprintRotationScale);
        mix(q.y, kFingerprintRotationScale);
        mix(q.z, kFingerprintRotationScale);
        mix(q.w, kFingerprintRotationScale);
    }
    return hash;
}

uint32_t BossAnimBody::SwordFingerprint(const Boss& boss, const std::string& clip) {
    const BossClipSwordTrack* track = TrackOf(boss, clip);
    return track != nullptr ? track->fingerprint : 0u;
}

void BossAnimBody::CheckAimFingerprints(Boss& boss) {
    BossClipSwords& state = boss.clipSwords;
    if (state.aimChecked || state.tracks.empty())
        return;
    state.aimChecked = true;
    for (const BossMove& move : boss.table.GetMoves()) {
        const BossClipSwordTrack* track = TrackOf(boss, move.clip);
        if (track == nullptr)
            continue;
        for (size_t k = 0; k < move.strikes.size(); ++k) {
            const BossStrikeAim& aim = move.strikes[k].aim;
            if (aim.samples.empty() || aim.fingerprint == track->fingerprint)
                continue;
            GameLog::WarnBounded<384>(
                "Boss",
                "狙いのずれの表が古い：技「%s」の %zu 刀目のクリップ「%s」の刀の動きが、計算した時と違います"
                "（指紋 %08x → %08x。Tools/Verify/verify.py aim を流す。それまでは古い角度のまま狙う）",
                move.name.c_str(), k + 1, move.clip.c_str(), aim.fingerprint, track->fingerprint);
        }
    }
}

bool BossAnimBody::ClipSwordPose(const Boss& boss, BossSwordPose& out) {
    const BossMove* move = CurrentMove(boss);
    if (move == nullptr || !ClipMove(boss, *move))
        return false;
    const BossClipSwordTrack& track = *TrackOf(boss, move->clip);
    const float frame = MoveElapsed(boss, *move);
    const float scale = boss.animBodyScale;
    const ClipSword now = SampleTrack(track, frame);
    const ClipSword next = SampleTrack(track, frame + 1.0f);
    out = BossSwordPose{};
    out.grip = BossMath::Mul(now.position, scale);
    out.direction = BladeDirection(now.rotation);
    // 両手で握った刀は霧をまとい、当たりが剣先の先へ伸びる。
    out.reach = boss.animBodyTwoHandReach * TwoHand(boss);
    // 斬る向き：剣先の動き（次の F まで）の、刀に直交する成分（刀光が刃から先に進む向き）。動いていなければ決めない。
    const Vec3 tipNow = BossMath::Add(now.position, BossMath::Mul(out.direction, boss.swordLength));
    const Vec3 tipNext = BossMath::Add(next.position, BossMath::Mul(BladeDirection(next.rotation), boss.swordLength));
    const Vec3 across = BossMath::ProjectOut(BossMath::Sub(tipNext, tipNow), out.direction);
    if (BossMath::Length(across) > 1e-4f)
        out.edge = BossMath::Normalize(across);
    return true;
}

float BossAnimBody::TwoHand(const Boss& boss) {
    const BossMove* move = CurrentMove(boss);
    if (move == nullptr || !ClipMove(boss, *move))
        return 0.0f;
    const Boss& s = boss;
    const ClipSword now = SampleTrack(*TrackOf(boss, move->clip), MoveElapsed(boss, *move));
    const float gap = BossMath::Length(BossMath::Sub(now.leftHand, now.position));
    const float u = (s.animBodyTwoHandFar - gap) / std::max(1e-3f, s.animBodyTwoHandFar - s.animBodyTwoHandNear);
    return BossMath::Smooth(u);
}

bool BossAnimBody::IdleSwordPose(const Boss& boss, BossSwordPose& out) {
    const BossClipSwords& state = boss.clipSwords;
    const BossMove* move = CurrentMove(boss);
    if (!state.idleReady || (move != nullptr && ClipMove(boss, *move)))
        return false;
    out = BossSwordPose{};
    out.grip = BossMath::Mul(state.idlePosition, boss.animBodyScale);
    out.direction = BladeDirection(state.idleRotation);
    return true;
}

bool BossAnimBody::LeftHandPoint(const Boss& boss, HIKARI::GameProjectFloat3& out) {
    const BossMove* move = CurrentMove(boss);
    if (move == nullptr || !ClipMove(boss, *move))
        return false;
    const ClipSword now = SampleTrack(*TrackOf(boss, move->clip), MoveElapsed(boss, *move));
    const Vec3 root{boss.ground.x, boss.ground.y + BossPose::RootHeight(boss), boss.ground.z};
    out = BossMath::Add(root,
                        BossMath::RotateY(BossMath::Mul(now.leftHand, boss.animBodyScale), BossPose::BodyYaw(boss)));
    return true;
}

namespace {

bool ReadVisibleBones(HIKARI::WorldView& world, const Boss& boss, BossAnimBodyState& state, BossBodyPose& pose) {
    const HIKARI::ObjectView object = world.FindObject(HIKARI::Extend::HandleOf(boss.animBodyObject));
    Bones bones;
    if (!object.IsValid() || !world.GetAnimation().IsValid() ||
        !ReadBodySockets(world.GetAnimation(), object.GetHandle().value, boss, state.placed, bones))
        return false;

    const HIKARI::AnimationView animation = world.GetAnimation();
    PoseFromBones(bones, pose);
    // 腰（演出の間、胴の煙の域をここへ寄せる。クリップの中で体が下がる・戻るのに付いて行く）。
    HIKARI::GameProjectTransform hips{};
    if (world.GetAnimation().GetSocketTransform(object.GetHandle().value, kSkeletonRoot,
                                                HIKARI::GameProjectAnimationSocketSpace::Local, hips)) {
        state.hipsWorld =
            BossMath::Add(state.placed.position,
                          BossMath::Rotate(state.placed.rotation, BossMath::Mul(hips.position, state.placed.scale.x)));
        state.hipsSeen = true;
        state.chestWorld = bones.chest.position;
        state.headWorld = bones.head.position;
    }
    state.leftHandWorld = pose.leftHand.position;
    state.leftHandSeen = true;
    if (!state.bonesLogged) {
        state.bonesLogged = true;
        bool tassetsRead = true;
        for (std::string_view node : BossBodyModel::kTassetNodes) {
            HIKARI::GameProjectTransform tasset{};
            tassetsRead = animation.GetSocketTransform(object.GetHandle().value, node,
                                                       HIKARI::GameProjectAnimationSocketSpace::Local, tasset) &&
                          tassetsRead;
        }
        HIKARI::GameProjectTransform seen{};
        const bool read = world.GetAnimation().GetSocketTransform(object.GetHandle().value, boss.animBodySwordNode,
                                                                  HIKARI::GameProjectAnimationSocketSpace::World, seen);
        GameLog::InfoBounded<200>(
            "Boss", "[AnimBody] Bones tassets=%d sword=(%.2f,%.2f,%.2f) world=%d (%.2f,%.2f,%.2f)",
            static_cast<int>(tassetsRead), static_cast<double>(pose.sword.position.x),
            static_cast<double>(pose.sword.position.y), static_cast<double>(pose.sword.position.z),
            static_cast<int>(read), static_cast<double>(seen.position.x), static_cast<double>(seen.position.y),
            static_cast<double>(seen.position.z));
    }
    return true;
}

void StepTipSpeed(const Boss& boss, BossAnimBodyState& state, const BossMove* move, bool swordSeen, float reach,
                  float alpha, float seconds, BossBodyPose& pose) {
    // 刀に付く効果は、いつもこのフレームに描く刀（骨）に付ける。クリップの刀で当たる技（層が重なり切った後）は、剣先の
    // 速さだけ規則の時計の時刻のクリップの刀（当たり・斬撃と同じ）から取る。規則の時計の刀は、描く刀より 1 フレーム先に
    // ある（技の層の時刻はこの LateUpdate で頼み、エンジンの動画が次のフレームの Update で姿にする）うえ、担いだ刀の偏移も
    // 入っていないので、置き場所に使うと、速く振る所で刀光・刃口の光が刀から離れる。
    if (move == nullptr || !BossAnimBody::ClipMove(boss, *move) || state.layerWeight < 0.999f) {
        if (!swordSeen)
            return;
        const Vec3 direction = BossMath::Rotate(pose.sword.rotation, {0.0f, 0.0f, 1.0f});
        const Vec3 tip = BossMath::Add(pose.sword.position, BossMath::Mul(direction, reach));
        pose.swordTipClearance = tip.y - boss.ground.y;
        if (state.lastTipValid && seconds > 0.0f)
            state.tipSpeed = BossMath::Length(BossMath::Sub(tip, state.lastTip)) / seconds;
        state.lastTip = tip;
        state.lastTipValid = true;
        return;
    }
    const BossClipSwordTrack& track = *TrackOf(boss, move->clip);
    const float frame = MoveElapsed(boss, *move) + AlphaFrames(boss, alpha);
    const Quat body = state.placed.rotation;
    const float scale = state.placed.scale.x;
    // 模型の空間の刀 → 見えている刀（骨格の体の足元・向き・大きさ）。剣先は刀の向き（+Z）へ見える刀の長さ。
    const auto place = [&](const ClipSword& sword, BossBodyPlacement& out) {
        out.position =
            BossMath::Add(state.placed.position, BossMath::Rotate(body, BossMath::Mul(sword.position, scale)));
        out.rotation = BossMath::Multiply(BossMath::Multiply(body, sword.rotation), kSwordAxes);
        return BossMath::Add(out.position, BossMath::Mul(BossMath::Rotate(out.rotation, {0.0f, 0.0f, 1.0f}), reach));
    };
    BossBodyPlacement rules = pose.sword;
    const Vec3 tip = place(SampleTrack(track, frame), rules);
    BossBodyPlacement later = pose.sword;
    const Vec3 tipLater = place(SampleTrack(track, frame + 1.0f), later);
    // 骨を読めなかったフレームだけ、クリップの刀に置く。
    if (!swordSeen)
        pose.sword = rules;
    const Vec3 shown =
        swordSeen ? BossMath::Add(pose.sword.position,
                                  BossMath::Mul(BossMath::Rotate(pose.sword.rotation, {0.0f, 0.0f, 1.0f}), reach))
                  : tip;
    pose.swordTipClearance = shown.y - boss.ground.y;
    state.tipSpeed = BossMath::Length(BossMath::Sub(tipLater, tip)) / kSecondsPerFrame;
    state.lastTip = shown;
    state.lastTipValid = true;
}

} // namespace

void BossAnimBody::ApplyPose(HIKARI::WorldView& world, const Boss& boss, BossBody& look, float alpha, float seconds,
                             BossBodyPose& pose) {
    BossAnimBodyState& state = look.anim;
    const BossMove* move = CurrentMove(boss);
    state.tipSpeed = 0.0f;
    state.leftHandSeen = false;
    state.hipsSeen = false;
    if (!state.active) {
        state.lastTipValid = false;
        return;
    }
    const bool swordSeen = ReadVisibleBones(world, boss, state, pose);
    const float reach = BossBodyMath::VisibleSwordLength(boss, look);
    StepTipSpeed(boss, state, move, swordSeen, reach, alpha, seconds, pose);
}

} // namespace Project_TD2_2
