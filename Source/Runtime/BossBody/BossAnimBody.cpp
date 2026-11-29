#include "BossAnimBody.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

#include "HIKARI/Project/ActionViews.h"
#include "BossBodyComponent.h"
#include "BossBodyMath.h"
#include "BossBodyRig.h"
#include "../Boss/BossComponent.h"
#include "../Boss/BossFrame.h"
#include "../Boss/BossMath.h"
#include "../Boss/BossPose.h"
#include "../Boss/BossRules.h"
#include "HIKARI/Extend/World.h"

namespace Project_TD2_2 {

using BossMath::YawRotation;

namespace {

using BossMath::Nlerp;
using BossMath::Quat;
using BossMath::Vec3;

// 刀の骨の空間から、体に付く効果の刀の置き場所の約束（BossBodyRig.h：+Z が剣先）への、変わらない回転。登場の役者
// （BossIntroActor.cpp の kSwordOffset）と同じ模型・同じ骨なので同じ値（骨格を作り直したら一緒に直す）。
constexpr Quat kSwordAxes{0.0f, 0.707107f, 0.707107f, 0.0f};
// 兜・胴の骨から、体に付く効果の兜・胴の置き場所の約束への変換（BossIntroActor.cpp の kHelmOffset・kTorsoOffset と同じ値。
// 体に付く効果の置き場所を、見えている骨格の骨から出す。c-bc5908）。
constexpr Vec3 kHelmOffset{0.0f, 0.45625f, 0.05063f};
constexpr Quat kHelmTurn{0.104528f, 0.0f, 0.0f, 0.994522f};
constexpr Vec3 kTorsoOffset{0.0f, -0.30125f, 0.0675f};
// 袖口は、前腕の骨から手の骨へこの割合の所。
constexpr float kCuffAlong = 0.75f;
// 草摺の節点（模型の節点。登場の役者と同じ）。
constexpr std::array<std::string_view, 7> kTassetNodes{"Kusazuri0", "Kusazuri1", "Kusazuri2", "Kusazuri3",
                                                       "Kusazuri4", "Kusazuri5", "Kusazuri6"};
// 規則の時計の 1 F（60 Hz）の秒。クリップは秒で読む。
constexpr float kSecondsPerFrame = 1.0f / 60.0f;
// 刀の動きの指紋（c-884095）：FNV-1a の初めの値と掛ける数、丸める細かさ（位置は mm、回転は 1/10000）。
constexpr uint32_t kFingerprintBasis = 2166136261u;
constexpr uint32_t kFingerprintPrime = 16777619u;
constexpr float kFingerprintPositionScale = 1000.0f;
constexpr float kFingerprintRotationScale = 10000.0f;

// 骨格の体の模型の根の節点（Assets/Models/BossIntroActor。登場の役者と同じ模型）。隠す時はこの節点ごと隠す。
constexpr std::string_view kRootNode = "Boss_Rig";
// 技のクリップを重ねる層の根（骨格の一番上の骨。ここから下の骨全部にクリップの姿を重ねる）。
constexpr std::string_view kSkeletonRoot = "Hips";

// 技の規則の時計：技を始めてからの経過 F（前隙・攻撃中・後隙を通して）。
float MoveElapsed(const Boss& boss, const BossMove& move) {
    const float t = static_cast<float>(boss.stateFrame);
    switch (boss.phase) {
    case BossActPhase::Pre: return t;
    case BossActPhase::Act: return static_cast<float>(move.pre) + t;
    default: return static_cast<float>(move.pre + move.act) + t;
    }
}

void Show(HIKARI::ObjectView object, BossAnimBodyState& state) {
    if (state.shown == 1)
        return;
    (void)object.GetModel().ClearAllNodeVisibility();
    state.shown = 1;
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

// 見えている骨格の骨（世界）。骨は模型の空間で読み（1 フレーム前に描いた姿）、いまの置き場所（足元・向き・大きさ）を
// 掛ける：体が動く・回る時に 1 フレーム遅れて跳ばない（c-bc5908）。
struct Bones {
    HIKARI::GameProjectTransform chest, head, sword, rightArm, rightFore, rightHand, leftArm, leftFore, leftHand;
    std::array<HIKARI::GameProjectTransform, kTassetNodes.size()> tassets{};
    bool tassetsRead = false;
};

bool ReadBones(const HIKARI::AnimationView& animation, uint64_t handle, const Boss& settings,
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
    if (!(read("Spine2", out.chest) && read("Head", out.head) && read(settings.animBodySwordNode, out.sword) &&
          read("RightArm", out.rightArm) && read("RightForeArm", out.rightFore) && read("RightHand", out.rightHand) &&
          read("LeftArm", out.leftArm) && read("LeftForeArm", out.leftFore) &&
          read(settings.animBodyLeftHandNode, out.leftHand)))
        return false;
    out.tassetsRead = true;
    for (size_t k = 0; k < kTassetNodes.size(); ++k)
        out.tassetsRead = read(kTassetNodes[k], out.tassets[k]) && out.tassetsRead;
    return true;
}

void Put(BossBodyPlacement& placement, Vec3 position, Quat rotation) {
    placement.position = position;
    placement.rotation = rotation;
}

// 体に付く効果の置き場所を骨から（大きさは BossBodyRig::Base のまま。効果の大きさが変わらない）。
void PoseFromBones(const Bones& b, BossBodyPose& pose) {
    Put(pose.sword, b.sword.position, BossMath::Multiply(b.sword.rotation, kSwordAxes));
    Put(pose.head, BossMath::Add(b.head.position, BossMath::Rotate(b.head.rotation, kHelmOffset)),
        BossMath::Multiply(b.head.rotation, kHelmTurn));
    Put(pose.torso, BossMath::Add(b.chest.position, BossMath::Rotate(b.chest.rotation, kTorsoOffset)),
        b.chest.rotation);
    Put(pose.rightHand, b.rightHand.position, b.rightHand.rotation);
    Put(pose.leftHand, b.leftHand.position, b.leftHand.rotation);
    Put(pose.rightCuff, BossMath::Lerp(b.rightFore.position, b.rightHand.position, kCuffAlong), b.rightFore.rotation);
    Put(pose.leftCuff, BossMath::Lerp(b.leftFore.position, b.leftHand.position, kCuffAlong), b.leftFore.rotation);
    Put(pose.sode[0], b.rightArm.position, b.rightArm.rotation);
    Put(pose.sode[1], b.leftArm.position, b.leftArm.rotation);
    if (b.tassetsRead) {
        for (int k = 0; k < pose.tassetCount && static_cast<size_t>(k) < b.tassets.size(); ++k)
            Put(pose.tassets[static_cast<size_t>(k)], b.tassets[static_cast<size_t>(k)].position,
                b.tassets[static_cast<size_t>(k)].rotation);
    }
}

// 待機のクリップの始め（時刻 0）の刀の骨を、まだ読んでいなければ 1 度だけ読む（c-164cab。模型の空間）。固定 tick の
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
    if (!animation.SampleSocketTransformsAtTime(object.GetHandle().value, settings.animBodyIdleClip, 0.0f, 0u, names.data(),
                                                static_cast<uint32_t>(names.size()),
                                                HIKARI::GameProjectAnimationSocketSpace::Local, &out)) {
        state.idleFailed = true;
        char message[256]{};
        std::snprintf(message, sizeof(message),
                      "[AnimBody] 待機のクリップ「%s」の刀の骨（%s）を読めません。技の外の規則の剣は休めの構えにします",
                      settings.animBodyIdleClip.c_str(), settings.animBodySwordNode.c_str());
        BossLog::Warn(message);
        return;
    }
    state.idlePosition = out.position;
    state.idleRotation = out.rotation;
    state.idleReady = true;
    char message[200]{};
    std::snprintf(message, sizeof(message), "[AnimBody] IdleSword %s grip=(%.2f,%.2f,%.2f)", settings.animBodyIdleClip.c_str(),
                  static_cast<double>(out.position.x), static_cast<double>(out.position.y),
                  static_cast<double>(out.position.z));
    BossLog::Write(message);
}

void Hide(HIKARI::ObjectView object, BossAnimBodyState& state) {
    if (state.shown == 0)
        return;
    (void)object.GetModel().ClearAllNodeVisibility();
    if (object.GetModel().SetNodeVisibility(kRootNode, false).Succeeded())
        state.shown = 0;
}

// 担いだ刀を兜から逃がす回転（c-bb2080）：骨の局所の X・Y・Z の度（X の回転・Y の回転・Z の回転をこの順に重ねる）に、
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

// 担いだ刀を兜から逃がす（c-bb2080）：動かす骨が、待機のクリップの始め（刀を肩に担いだ姿）の所の近くにある間だけ、骨に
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
            char message[256]{};
            std::snprintf(message, sizeof(message), "[AnimBody] 担いだ刀を逃がす骨（%s）を待機のクリップから読めません",
                          look.animCarryBone.c_str());
            BossLog::Warn(message);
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
        char message[200]{};
        std::snprintf(message, sizeof(message), "[AnimBody] CarryOffset bone=%s rotation=(%.1f,%.1f,%.1f) weight=%.2f",
                      look.animCarryBone.c_str(), static_cast<double>(degrees.x), static_cast<double>(degrees.y),
                      static_cast<double>(degrees.z), static_cast<double>(state.carryWeight));
        BossLog::Write(message);
    }
    state.carryApplied = applied || state.carryApplied;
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
            BossLog::Warn("[AnimBody] 骨格の体の物体が無いか、動画の機能（Animation）が切ってあります。骨格の体を使いません");
        }
        return false;
    }
    const uint64_t handle = object.GetHandle().value;
    // 演出のクリップ（変わり目の演出が頼む。c-271cba）がある間は、技のクリップの代わりに、それを頼まれた時刻で重ねる。
    const bool cinematic = !state.cinematicClip.empty() && state.cinematicClip != state.failedClip;
    if (!cinematic && state.cinematicLayered) {
        // 演出のクリップを外す：最後の姿は待機の姿にそろえてあるので、短く混ぜて待機へ戻す。
        (void)animation.ClearMaskedPoseLayer(handle, std::max(0.0f, state.cinematicBlendOut));
        state.cinematicLayered = false;
        state.layerClip.clear();
        state.layerOffSeconds = 0.0f;
    }
    // 技のクリップ：技を出している間、表のアニメーションの列のクリップ。
    const BossMove* move = cinematic ? nullptr : CurrentMove(boss);
    const std::string* moveClip =
        cinematic ? &state.cinematicClip
                  : (move != nullptr && !move->clip.empty() && move->clip != state.failedClip ? &move->clip : nullptr);
    // 待機のクリップ（刀を肩に担ぐ姿）はどの状態でも下の層に流す（c-db1a15。気絶・撃破・変わり目の演出・クリップの
    // 無い技の間も、待機の姿で効果だけを出す）。
    const bool idle = !settings.animBodyIdleClip.empty() && settings.animBodyIdleClip != state.failedClip;
    if (moveClip == nullptr && !state.layerClip.empty()) {
        (void)animation.ClearMaskedPoseLayer(handle, settings.animBodyBlendSeconds);
        state.layerClip.clear();
        state.layerOffSeconds = 0.0f;
    }
    if (moveClip == nullptr) {
        state.layerWeight = 0.0f;
        state.layerOffSeconds += std::max(0.0f, seconds);
    }
    if (moveClip == nullptr && !idle) {
        Hide(object, state);
        state.playing.clear();
        return false;
    }
    if (state.shown != 1)
        (void)animation.SetEvaluationEnabled(handle, 1u);
    const auto fail = [&](const std::string& clip) {
        // 流せないクリップは、骨格の体を隠す（初期の姿の体を見せない）。
        if (state.failedClip != clip) {
            state.failedClip = clip;
            char message[256]{};
            std::snprintf(message, sizeof(message), "[AnimBody] クリップ「%s」を流せません（模型にその名前のクリップが無い）",
                          clip.c_str());
            BossLog::Warn(message);
        }
        Hide(object, state);
        return false;
    };
    // このフレームに基の層のクリップを流し始めたか（隠していた体を、このフレームには見せない：下の Show の前）。
    bool startedNow = false;
    // 下の層：待機のクリップを繰り返す（無ければ骨格の初期の姿のまま、技のクリップの層が全身を覆う）。
    if (idle && state.playing != settings.animBodyIdleClip) {
        if (!animation.CrossFade(handle, settings.animBodyIdleClip, settings.animBodyBlendSeconds, 1u, 1u))
            return fail(settings.animBodyIdleClip);
        state.playing = settings.animBodyIdleClip;
        startedNow = true;
    }
    // 上の層：技のクリップを、技の規則の時計の時刻の姿で重ねる。長さはクリップの長さ（表から決めた時）か技の長さ。
    if (moveClip != nullptr) {
        // 下の層に流せるクリップが無いと、動画の部品は骨格の初期の姿のままで、上の層も効かない（T ポーズになった）。
        // 待機のクリップが無い時は、技のクリップを下の層に置いて止めておく（姿は上の層が時刻で決める）。
        if (!idle && state.playing != *moveClip) {
            if (!animation.Play(handle, *moveClip, 0u, 1u))
                return fail(*moveClip);
            (void)animation.Pause(handle);
            state.playing = *moveClip;
            startedNow = true;
        }
        float normalized = std::clamp(state.cinematicNormalized, 0.0f, 1.0f);
        float weight = 1.0f;
        if (!cinematic) {
            const float length =
                static_cast<float>(move->clipFrames > 0 ? move->clipFrames : move->pre + move->act + move->post);
            const float elapsed = MoveElapsed(boss, *move) + std::clamp(alpha, 0.0f, 1.0f);
            normalized = std::clamp(elapsed / std::max(1.0f, length), 0.0f, 1.0f);
            // 待機の姿から重ね始める時（層を外し切った後）は、重みを混ぜる長さで 0 から上げる（技の始めの姿へ跳ばない）。
            // 技から技へ続く時・外している途中で次の技が始まった時は 1 のまま（1 つの層しか無いので、混ぜる元が無い）。
            if (state.layerClip != *moveClip)
                state.layerFromIdle =
                    idle && state.layerClip.empty() && state.layerOffSeconds >= std::max(0.0f, settings.animBodyBlendSeconds);
            const float blendFrames = std::max(1.0f, settings.animBodyBlendSeconds * 60.0f);
            weight = state.layerFromIdle ? BossMath::Smooth(elapsed / blendFrames) : 1.0f;
        } else {
            // 演出はカットで入るので、混ぜずに初めから全身をクリップの姿にする。
            state.layerFromIdle = false;
        }
        state.layerWeight = weight;
        // 時刻を指定する層は毎フレーム置き直すので、混ぜる長さは 0（0 より大きいと置き直すたびに混ぜ始めから
        // やり直し、重みが上がらず骨格の初期の姿＝T ポーズになる。登場の役者と同じ）。重みは毎フレームここで決める。
        if (!animation.SetMaskedPoseLayer(handle, *moveClip, kSkeletonRoot, normalized, weight, 0.0f))
            return fail(*moveClip);
        if (state.layerClip != *moveClip) {
            HIKARI::GameProjectAnimationState animator{};
            const bool read = animation.GetState(handle, animator);
            char message[256]{};
            std::snprintf(
                message, sizeof(message),
                "[AnimBody] MoveClip %s frames=%d move=%s state=%d valid=%d duration=%.2f weight=%.2f base=%s",
                moveClip->c_str(), move != nullptr ? move->clipFrames : 0,
                move != nullptr ? move->name.c_str() : "(cinematic)", static_cast<int>(read),
                static_cast<int>(animator.valid), static_cast<double>(animator.durationSeconds),
                static_cast<double>(animator.transitionWeight), state.playing.c_str());
            BossLog::Write(message);
        }
        state.layerClip = *moveClip;
        state.cinematicLayered = cinematic;
    }
    // 隠していた体を、このフレームに流し始めたクリップのまま見せると、エンジンの動画の評価（次のフレームの Update。こちらは
    // LateUpdate）の前の、骨格の初期の姿（T ポーズ）が 1 フレーム描かれる（c-f0e46f）。このフレームは隠したままにし、次の
    // フレームから見せる。登場の間は Hold が待機を流しておくので、役者から替わる時はここを通らない。
    if (startedNow && state.shown != 1) {
        Hide(object, state);
        return false;
    }
    Show(object, state);
    StepCarry(animation, handle, settings, look, seconds);
    // ボスの足元（体の中心から体の高さの半分だけ下）と向きに置く。傾き・揺れは骨格の動画が受け持つ。
    HIKARI::GameProjectTransform placed{};
    placed.position = {body.position.x, body.position.y - boss.bodyHalfHeight * body.scale.y, body.position.z};
    placed.rotation = YawRotation(BossPose::BodyYaw(boss));
    placed.scale = {settings.animBodyScale, settings.animBodyScale, settings.animBodyScale};
    (void)object.SetWorldTransform(placed);
    state.placed = placed;
    state.active = true;
    return true;
}

void BossAnimBody::Stop(HIKARI::WorldView& world, const Boss& boss, BossBody& look) {
    BossAnimBodyState& state = look.anim;
    state.active = false;
    state.playing.clear();
    if (!boss.animBodyObject.IsAlive())
        return;
    if (const HIKARI::ObjectView object = world.FindObject(HIKARI::Extend::HandleOf(boss.animBodyObject)); object.IsValid()) {
        if (!state.layerClip.empty() && world.GetAnimation().IsValid())
            (void)world.GetAnimation().ClearMaskedPoseLayer(object.GetHandle().value, 0.0f);
        state.layerClip.clear();
        if (state.carryApplied && !look.animCarryBone.empty() && world.GetAnimation().IsValid())
            (void)world.GetAnimation().ClearNodeLocalTransformOffset(object.GetHandle().value, look.animCarryBone);
        state.carryApplied = false;
        Hide(object, state);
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
    if (!state.layerClip.empty()) {
        (void)animation.ClearMaskedPoseLayer(handle, 0.0f);
        state.layerClip.clear();
    }
    Hide(object, state);
    const std::string& idle = boss.animBodyIdleClip;
    if (idle.empty() || idle == state.failedClip || state.playing == idle)
        return;
    // 隠したまま評価させる（模型の節点を隠しても、動画の部品は姿を更新し続ける）。替わった時は、もう待機の姿になっている。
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
    // 担いだ刀の偏移（見た目だけ。c-bb2080）は、規則の刀を読む前に外す。次の描画のフレームに掛け直る。
    if (!carryBone.empty())
        (void)animation.ClearNodeLocalTransformOffset(handle, carryBone);
    const std::array<std::string_view, 2> names{settings.animBodySwordNode, settings.animBodyLeftHandNode};
    for (const BossMove* move : wanted) {
        BossClipSwordTrack track;
        track.clip = move->clip;
        const size_t count = static_cast<size_t>(move->clipFrames) + 1u;
        track.swordPosition.reserve(count);
        track.swordRotation.reserve(count);
        track.leftHand.reserve(count);
        track.leftHandRotation.reserve(count);
        bool ok = true;
        for (size_t f = 0; f < count && ok; ++f) {
            // 模型の空間（Local。節点の全体の行列）で読む。体の置き場所（足元・向き・大きさ）は使う時に掛ける。
            std::array<HIKARI::GameProjectTransform, 2> out{};
            ok = animation.SampleSocketTransformsAtTime(handle, move->clip, static_cast<float>(f) * kSecondsPerFrame,
                                                        0u, names.data(), static_cast<uint32_t>(names.size()),
                                                        HIKARI::GameProjectAnimationSocketSpace::Local, out.data());
            track.swordPosition.push_back(out[0].position);
            track.swordRotation.push_back(out[0].rotation);
            track.leftHand.push_back(out[1].position);
            track.leftHandRotation.push_back(out[1].rotation);
        }
        char message[320]{};
        if (!ok) {
            state.failed.push_back(move->clip);
            std::snprintf(message, sizeof(message),
                          "[AnimBody] クリップ「%s」の刀の骨（%s・%s）を読めません。この技は今までの構えの刀で当てます",
                          move->clip.c_str(), settings.animBodySwordNode.c_str(), settings.animBodyLeftHandNode.c_str());
            BossLog::Warn(message);
            continue;
        }
        track.fingerprint = SwordFingerprint(track);
        const Vec3 tip0 = BossMath::Add(track.swordPosition.front(),
                                        BossMath::Mul(BladeDirection(track.swordRotation.front()), boss.swordLength));
        std::snprintf(message, sizeof(message),
                      "[AnimBody] SwordTrack %s frames=%zu grip0=(%.2f,%.2f,%.2f) tip0=(%.2f,%.2f,%.2f)",
                      move->clip.c_str(), count, static_cast<double>(track.swordPosition.front().x),
                      static_cast<double>(track.swordPosition.front().y),
                      static_cast<double>(track.swordPosition.front().z), static_cast<double>(tip0.x),
                      static_cast<double>(tip0.y), static_cast<double>(tip0.z));
        BossLog::Write(message);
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
            char message[384]{};
            std::snprintf(message, sizeof(message),
                          "狙いのずれの表が古い：技「%s」の %zu 刀目のクリップ「%s」の刀の動きが、計算した時と違います"
                          "（指紋 %08x → %08x。Tools/Verify/verify.py aim を流す。それまでは古い角度のまま狙う）",
                          move.name.c_str(), k + 1, move.clip.c_str(), aim.fingerprint, track->fingerprint);
            BossLog::Warn(message);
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
    // 両手で握った刀は霧をまとい、当たりが剣先の先へ伸びる（c-40f6c1）。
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

void BossAnimBody::ApplyPose(HIKARI::WorldView& world, const Boss& boss, BossBody& look, float alpha,
                             float seconds, BossBodyPose& pose) {
    BossAnimBodyState& state = look.anim;
    const BossMove* move = CurrentMove(boss);
    state.tipSpeed = 0.0f;
    state.leftHandSeen = false;
    state.swordSeen = false;
    state.hipsSeen = false;
    if (!state.active) {
        state.lastTipValid = false;
        return;
    }
    // 体に付く効果（刀光・刀の霞・手の光・まとう霧・胴の火と煙・目・変わり目の刀身の火）は、見えている骨格の骨の所に
    // 付ける（待機の姿の間も。c-40f6c1・c-bc5908）。
    const HIKARI::ObjectView object = world.FindObject(HIKARI::Extend::HandleOf(boss.animBodyObject));
    Bones bones;
    if (object.IsValid() && world.GetAnimation().IsValid() &&
        ReadBones(world.GetAnimation(), object.GetHandle().value, boss, state.placed, bones)) {
        PoseFromBones(bones, pose);
        // 腰（演出の間、胴の煙の域をここへ寄せる。クリップの中で体が下がる・戻るのに付いて行く）。
        HIKARI::GameProjectTransform hips{};
        if (world.GetAnimation().GetSocketTransform(object.GetHandle().value, kSkeletonRoot,
                                                    HIKARI::GameProjectAnimationSocketSpace::Local, hips)) {
            state.hipsWorld = BossMath::Add(
                state.placed.position,
                BossMath::Rotate(state.placed.rotation, BossMath::Mul(hips.position, state.placed.scale.x)));
            state.hipsSeen = true;
            state.chestWorld = bones.chest.position;
            state.headWorld = bones.head.position;
        }
        state.leftHandWorld = pose.leftHand.position;
        state.leftHandSeen = true;
        state.swordGripWorld = pose.sword.position;
        state.swordDirectionWorld = BossMath::Rotate(pose.sword.rotation, {0.0f, 0.0f, 1.0f});
        state.swordSeen = true;
        if (!state.bonesLogged) {
            state.bonesLogged = true;
            HIKARI::GameProjectTransform seen{};
            const bool read =
                world.GetAnimation().GetSocketTransform(object.GetHandle().value, boss.animBodySwordNode,
                                                        HIKARI::GameProjectAnimationSocketSpace::World, seen);
            char message[200]{};
            std::snprintf(message, sizeof(message),
                          "[AnimBody] Bones tassets=%d sword=(%.2f,%.2f,%.2f) world=%d (%.2f,%.2f,%.2f)",
                          static_cast<int>(bones.tassetsRead), static_cast<double>(pose.sword.position.x),
                          static_cast<double>(pose.sword.position.y), static_cast<double>(pose.sword.position.z),
                          static_cast<int>(read), static_cast<double>(seen.position.x),
                          static_cast<double>(seen.position.y), static_cast<double>(seen.position.z));
            BossLog::Write(message);
        }
    }
    const float reach = BossBodyMath::VisibleSwordLength(boss, look);
    // クリップの刀で当たる技（層が重なり切った後）：刀は規則の時計の時刻のクリップの刀（当たり・斬撃と同じ）。
    if (move == nullptr || !ClipMove(boss, *move) || state.layerWeight < 0.999f) {
        if (!state.swordSeen)
            return;
        const Vec3 tip = BossMath::Add(state.swordGripWorld, BossMath::Mul(state.swordDirectionWorld, reach));
        pose.swordTipClearance = tip.y - boss.ground.y;
        if (state.lastTipValid && seconds > 0.0f)
            state.tipSpeed = BossMath::Length(BossMath::Sub(tip, state.lastTip)) / seconds;
        state.lastTip = tip;
        state.lastTipValid = true;
        return;
    }
    const BossClipSwordTrack& track = *TrackOf(boss, move->clip);
    const float frame = MoveElapsed(boss, *move) + std::clamp(alpha, 0.0f, 1.0f);
    const Quat body = state.placed.rotation;
    const float scale = state.placed.scale.x;
    // 模型の空間の刀 → 見えている刀（骨格の体の足元・向き・大きさ）。剣先は刀の向き（+Z）へ見える刀の長さ。
    const auto place = [&](const ClipSword& sword, BossBodyPlacement& out) {
        out.position =
            BossMath::Add(state.placed.position, BossMath::Rotate(body, BossMath::Mul(sword.position, scale)));
        out.rotation = BossMath::Multiply(BossMath::Multiply(body, sword.rotation), kSwordAxes);
        return BossMath::Add(out.position, BossMath::Mul(BossMath::Rotate(out.rotation, {0.0f, 0.0f, 1.0f}), reach));
    };
    const Vec3 tip = place(SampleTrack(track, frame), pose.sword);
    BossBodyPlacement later = pose.sword;
    const Vec3 tipLater = place(SampleTrack(track, frame + 1.0f), later);
    pose.swordTipClearance = tip.y - boss.ground.y;
    state.tipSpeed = BossMath::Length(BossMath::Sub(tipLater, tip)) / kSecondsPerFrame;
    state.lastTip = tip;
    state.lastTipValid = true;
}

} // namespace Project_TD2_2
