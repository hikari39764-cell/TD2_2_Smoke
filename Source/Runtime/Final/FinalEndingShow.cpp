#include "FinalEndingShow.h"

#include <algorithm>

#include "HIKARI/Extend/World.h"
#include "../Boss/BossMath.h"
#include "../Boss/BossShowPlayback.h"
#include "../BossBody/BossCinematicShared.h"
#include "../Common/ComponentLookup.h"
#include "../Common/VectorMath.h"
#include "../Gourd/GourdComponent.h"
#include "../Gourd/GourdRules.h"
#include "../Mount/CloudMountComponent.h"
#include "../Player/Player.h"
#include "../Player/PlayerLook.h"
#include "FinalChaseBlur.h"
#include "FinalEndingShots.h"
#include "FinalEndingStage.h"
#include "FinalPhaseLens.h"
#include "FinalPhaseRules.h"
#include "FinalShowCamera.h"

namespace Project_TD2_2::FinalEndingShow {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;

// 演出のクリップを外す時に、ふだんの姿（雲の上）へ混ぜる長さ (秒)。
constexpr float kClipBlendOutSeconds = 0.3f;
// 渡しの間、ゲームのカメラが向いておく所：プレイヤーの、舞台の前へこの距離 (m)。
constexpr float kFocusDistance = 30.0f;

bool Acting(const FinalEndingState& state) { return state.beat == FinalEndingBeat::Show && !state.skipped; }

FinalLensSettings SettingsOf(const FinalEnding& ending) {
    FinalLensSettings settings;
    settings.barsAspect = ending.endingBarsAspect;
    settings.barsFadeSeconds = ending.endingBarsFadeSeconds;
    settings.focusNearBlurPixels = ending.endingFocusNearBlurPixels;
    settings.focusFarBlurPixels = ending.endingFocusFarBlurPixels;
    settings.focusRangeShare = ending.endingFocusRangeShare;
    settings.focusNearShare = ending.endingFocusNearShare;
    settings.focusFarShare = ending.endingFocusFarShare;
    settings.focusFadeSeconds = ending.endingFocusFadeSeconds;
    settings.motionBlurShutter = ending.endingMotionBlurShutter;
    settings.motionBlurMaxPixels = ending.endingMotionBlurMaxPixels;
    settings.motionBlurBlendSeconds = ending.endingMotionBlurBlendSeconds;
    return settings;
}

// プレイヤーの模型と雲の根を、この描画のフレームの時刻の表の姿に置く（固定 tick の体は付いて行くだけ）。
void PlacePlayer(const FinalEnding& ending, float seconds, uint64_t frameIndex) {
    const FinalEndingStage::PlayerPose pose =
        FinalEndingStage::PlayerAt(ending.state, seconds, ending.endingBlendPlayerSeconds);
    HIKARI::GameProjectTransform root{};
    root.position = pose.center;
    root.rotation = FinalEndingStage::PlayerRotation(pose);
    root.scale = {1.0f, 1.0f, 1.0f};
    ComponentLookup::ForEachGame<PlayerLook>([&](HIKARI::ObjectView, PlayerLook& look) {
        look.showRootFrame = frameIndex;
        look.showRoot = root;
    });
    ComponentLookup::ForEachGame<CloudMount>([&](HIKARI::ObjectView, CloudMount& mount) {
        mount.showRootFrame = frameIndex;
        // 雲は足元に置かれる（体の中心の真下）。体が傾く・横転する間も足の下に付くように、体の回転で回した足元から
        // 逆算した中心を渡す。
        const float below = mount.standOffset + mount.cloudBelowFeet;
        const Vec3 feet = VectorMath::Add(pose.center, VectorMath::Rotate(root.rotation, Vec3{0.0f, -below, 0.0f}));
        mount.showRootCenter = Vec3{feet.x, feet.y + below, feet.z};
        mount.showRootYaw = pose.yaw / VectorMath::kRadiansPerDegree;
        // 雲の傾きは右が下がる向きが正、表は左が下がる向きが正。
        mount.showRootBank = -pose.bank / VectorMath::kRadiansPerDegree;
    });
}

// ひょうたん：表の置き方で、空に置く（見た目だけ）か、プレイヤーの手に持たせる。背中の間は触らない。
void PlaceGourd(const FinalEnding& ending, float seconds, uint64_t frameIndex) {
    const FinalEndingStage::GourdPose pose = FinalEndingStage::GourdAt(ending.state, seconds);
    int hold = 0;
    switch (pose.mode) {
    case FinalEndingGourdMode::Free:
        ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView, Gourd& gourd) {
            GourdRules::SetShowPose(gourd, pose.center, pose.rotation, pose.scale, 1);
        });
        return;
    case FinalEndingGourdMode::RightHand: hold = kPlayerShowHoldRight; break;
    case FinalEndingGourdMode::BothHands: hold = kPlayerShowHoldBoth; break;
    case FinalEndingGourdMode::LeftHand: hold = kPlayerShowHoldLeft; break;
    case FinalEndingGourdMode::Drink: hold = kPlayerShowHoldDrink; break;
    default: return;
    }
    ComponentLookup::ForEachGame<PlayerLook>([&](HIKARI::ObjectView, PlayerLook& look) {
        look.showHoldFrame = frameIndex;
        look.showHold = hold;
    });
}

// プレイヤーの模型へ、資産のクリップの区間（PlayerAnim.<クリップ>）を頼む。演技の間は、終わった区間も次の区間まで最後の
// 姿で持つ。演技が終われば外す（ふだんの姿＝雲の上へ混ぜて戻る）。
void DriveClip(FinalEnding& ending, float ahead) {
    FinalEndingState& state = ending.state;
    const FinalClipCue* clip = Acting(state) ? FinalPhaseRules::ClipAt(state.playerClips, ahead, true) : nullptr;
    if (clip == nullptr && !state.playerClipShown)
        return;
    ComponentLookup::ForEachGame<PlayerLook>([&](HIKARI::ObjectView, PlayerLook& look) {
        look.cinematicBlendOut = kClipBlendOutSeconds;
        look.cinematicAim = false;
        if (clip == nullptr) {
            look.cinematicClip.clear();
            return;
        }
        look.cinematicClip = clip->clip;
        look.cinematicNormalized = FinalPhaseRules::ClipProgress(*clip, ahead);
    });
    state.playerClipShown = clip != nullptr;
}

// ゲームのカメラが向いておく所：プレイヤーの、舞台の前。
Vec3 Focus(const FinalEnding& ending) {
    Vec3 focus = ending.state.focus;
    const Vec3 forward = BossMath::Forward(FinalEndingStage::StageAt(ending.state, ending.state.showSeconds).yaw);
    bool found = false;
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView object, Player&) {
        HIKARI::GameProjectTransform transform{};
        if (found || !object.GetWorldTransform(transform))
            return;
        found = true;
        focus = VectorMath::Add(transform.position, VectorMath::Scale(forward, kFocusDistance));
    });
    return focus;
}

} // namespace

void Update(HIKARI::WorldView& world, FinalEnding& ending, const HIKARI::FrameContext& frame) {
    FinalEndingState& state = ending.state;
    if (state.beat == FinalEndingBeat::None || state.beat == FinalEndingBeat::Failed)
        return;
    const float dt = std::max(0.0f, frame.gameDt);
    const float rate = BossShowPlayback::ClampRate(ending.endingPlaybackRate);
    if (state.beat == FinalEndingBeat::Show) {
        if (!BossCinematicShared::FollowSequence(
                world, state, dt, rate,
                "[FinalEnding] 演出の資産の時刻が進みません（演出の機能が切ってある？）。ゲームの時間で流します"))
            state.showSeconds += dt * rate;
    } else if (state.beat == FinalEndingBeat::Settle) {
        state.showSeconds += dt * rate;
        state.settleClock += dt;
    }
    if (Acting(state)) {
        PlaceStage(ending, state.showSeconds);
        PlacePlayer(ending, state.showSeconds, frame.frameIndex);
        PlaceGourd(ending, state.showSeconds, frame.frameIndex);
    }
    FinalEndingShots::Update(world, ending, state.showSeconds, dt, Acting(state));
    // 姿の層はエンジンの動画の更新が次のフレームに読むので、もう 1 歩先の時刻を頼む（入りの演出と同じ）。
    DriveClip(ending, state.showSeconds + dt * rate);
}

void Late(HIKARI::WorldView& world, FinalEnding& ending, float seconds) {
    FinalEndingState& state = ending.state;
    if (state.beat == FinalEndingBeat::None || state.beat == FinalEndingBeat::Failed)
        return;
    const float dt = std::max(0.0f, seconds);
    const bool showing = Acting(state);
    BossCinematicShared::KeepFilmPose(world, state, showing);
    // レンズの効果（黒帯・ピント・動きのぼかし）：演技の間だけ。渡しの段から引っ込める。
    FinalPhaseLens::Submit(world, SettingsOf(ending), state.lens, state.showSeconds, showing, dt);
    // 追い撮りのぶれ（区間 Chase の強さ。演技の外では 0 へ寄り、模型の分類の印を外す）。
    FinalChaseBlur::Submit(world, ending, state.lens.chase, dt);
    if (state.beat == FinalEndingBeat::Show || state.beat == FinalEndingBeat::Settle)
        state.focus = Focus(ending);
    // 飛ばした時は渡さない（すぐゲームのカメラ）。
    if (state.skipped)
        return;
    // 引き継ぎの間は頼まない：ゲームのカメラをそのまま走らせ、資産の最初の区間がそこから最初のカメラへ混ぜる
    // （頼むと、ゲームのカメラが前のフレームの画の姿勢で止まり、プレイヤーに置いて行かれる）。
    if (state.beat == FinalEndingBeat::Show && state.showSeconds < ending.endingCameraTakeoverSeconds)
        return;
    FinalShowCamera::Handoff handoff;
    handoff.showing = state.beat == FinalEndingBeat::Show;
    handoff.settling = state.beat == FinalEndingBeat::Settle;
    handoff.filmValid = state.filmValid;
    handoff.filmEye = state.filmEye;
    handoff.filmTarget = state.filmTarget;
    handoff.filmFov = state.filmFov;
    handoff.settleClock = state.settleClock;
    handoff.settleSeconds = ending.endingSettleSeconds;
    handoff.focus = state.focus;
    ComponentLookup::ForEachGame<Player>(
        [&](HIKARI::ObjectView, Player& player) { FinalShowCamera::Submit(handoff, player); });
}

void PlaceStage(const FinalEnding& ending, float seconds) {
    const HIKARI::ObjectView stage = HIKARI::Extend::ObjectOf(ending.endingStageObject);
    if (!ending.endingStageObject.IsAlive() || !stage.IsValid())
        return;
    const FinalEndingStagePose pose = FinalEndingStage::StageAt(ending.state, seconds);
    HIKARI::GameProjectTransform transform{};
    (void)stage.GetWorldTransform(transform);
    transform.position = pose.origin;
    transform.rotation = BossMath::YawRotation(pose.yaw);
    (void)stage.SetWorldTransform(transform);
}

void Stop(HIKARI::WorldView& world, FinalEnding& ending) {
    FinalEndingState& state = ending.state;
    FinalChaseBlur::Stop(ending);
    FinalEndingShots::Reset(world, ending);
    if (state.playerClipShown) {
        ComponentLookup::ForEachGame<PlayerLook>(
            [&](HIKARI::ObjectView, PlayerLook& look) { look.cinematicClip.clear(); });
        state.playerClipShown = false;
    }
}

} // namespace Project_TD2_2::FinalEndingShow
