#include "OpeningShow.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Project/UiView.h"
#include "../Boss/BossMath.h"
#include "../Boss/BossShowPlayback.h"
#include "../BossBody/BossCinematicShared.h"
#include "../Common/ComponentLookup.h"
#include "../Common/FluidSubmit.h"
#include "../Common/GameSession.h"
#include "../Common/UiLayout.h"
#include "../Common/VectorMath.h"
#include "../Final/FinalPhaseLens.h"
#include "../Final/FinalPhaseRules.h"
#include "../Final/FinalShowCamera.h"
#include "../Mount/CloudMountSpeedFx.h"
#include "../Player/Player.h"
#include "../Player/PlayerLook.h"
#include "OpeningComponent.h"
#include "OpeningRules.h"
#include "OpeningTable.h"

namespace Project_TD2_2::OpeningShow {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;

// 演出のクリップを外す時に、ふだんの姿へ混ぜる長さ (秒)。
constexpr float kClipBlendOutSeconds = 0.3f;
// 渡しの間、ゲームのカメラが向いておく所：プレイヤーの、舞台の前へこの距離 (m)。
constexpr float kFocusDistance = 30.0f;
// 覆いの出し元と重ね順（レンズの黒帯 90 のすぐ下。黒帯が覆いの上に乗る）。
constexpr uint64_t kCoverId = 0x5444324F01ull;
constexpr int kCoverOrder = 89;
// 速さの線（FlightSpeed）の出し元と優先度（筋斗雲の速度感と同じ段。開幕の間は雲に乗っていないので競わない）。
constexpr uint64_t kSpeedSource = 0x5444324F02ull;
constexpr int kSpeedPriority = 0;
// これより弱い速さの線は出さない（ならしの尾を切る）。
constexpr float kSpeedOff = 0.01f;
// 流体へ送る物の番号（この部品の物体が持ち主）。
constexpr uint64_t kPunchAbsorbInstance = 1u;
constexpr uint64_t kPunchPushInstance = 2u;
constexpr uint64_t kLandPushInstance = 3u;
constexpr uint64_t kBurstAbsorbInstance = 4u;
constexpr uint64_t kBurstPushInstance = 5u;
// 流体の通り道の番号（0〜7）の上限。
constexpr int kMaxChannel = 7;

bool Acting(const OpeningState& state) { return state.beat == OpeningBeat::Show && !state.skipped; }

float Rate(const Opening& opening) { return BossShowPlayback::ClampRate(opening.playbackRate); }

uint32_t ChannelBit(int index) { return 1u << static_cast<uint32_t>(std::clamp(index, 0, kMaxChannel)); }

FinalLensSettings SettingsOf(const Opening& opening) {
    FinalLensSettings settings;
    settings.barsAspect = opening.barsAspect;
    settings.barsFadeSeconds = opening.barsFadeSeconds;
    settings.focusNearBlurPixels = opening.focusNearBlurPixels;
    settings.focusFarBlurPixels = opening.focusFarBlurPixels;
    settings.focusRangeShare = opening.focusRangeShare;
    settings.focusNearShare = opening.focusNearShare;
    settings.focusFarShare = opening.focusFarShare;
    settings.focusFadeSeconds = opening.focusFadeSeconds;
    settings.motionBlurShutter = opening.motionBlurShutter;
    settings.motionBlurMaxPixels = opening.motionBlurMaxPixels;
    settings.motionBlurBlendSeconds = opening.motionBlurBlendSeconds;
    return settings;
}

// 覆ったままにした後、消えていく濃さ（elapsed は覆い始めてからの秒）。
float CoverFade(const Opening& opening, float elapsed) {
    const float after = elapsed - opening.coverHoldSeconds;
    if (after <= 0.0f)
        return 1.0f;
    if (!(opening.coverFadeSeconds > 0.0f))
        return 0.0f;
    return 1.0f - VectorMath::Smoothstep(VectorMath::Clamp01(after / opening.coverFadeSeconds));
}

// 覆いの濃さ（0〜1）：流すと決めた後、始まる前は 1。演技の間は見た目の時計で消していく。飛ばした・済んだ後は 0。
float CoverAmount(const Opening& opening) {
    const OpeningState& state = opening.state;
    if (!state.pending || state.skipped)
        return 0.0f;
    switch (state.beat) {
    case OpeningBeat::None: return 1.0f;
    case OpeningBeat::Show:
    case OpeningBeat::Settle: return CoverFade(opening, state.showSeconds);
    case OpeningBeat::Failed: return CoverFade(opening, state.coverClock);
    default: return 0.0f;
    }
}

// 画面いっぱいに塗る。窓の縦横比が 16:9 でない時も隙間が出ないよう、基準の画面より外まで塗る。
void SubmitCover(HIKARI::WorldView& world, const Opening& opening, float amount) {
    if (!(amount > 0.0f) || !(opening.coverColor.a > 0.0f))
        return;
    HIKARI::GameProjectUiSpriteRequest request{};
    request.sourceId = kCoverId;
    request.order = kCoverOrder;
    request.x = -request.referenceWidth;
    request.y = -request.referenceHeight;
    request.width = request.referenceWidth * 3.0f;
    request.height = request.referenceHeight * 3.0f;
    // 演技が始まったら、タイトルから引き継いだ明るい色から、霧の塊の中の色へ寄せて行く（覆いが消えた時に、明るさが段に
    // ならない）。
    const OpeningState& state = opening.state;
    const bool showing = state.beat == OpeningBeat::Show || state.beat == OpeningBeat::Settle;
    const float deep = showing && opening.coverDeepSeconds > 0.0f
                           ? VectorMath::Smoothstep(VectorMath::Clamp01(state.showSeconds / opening.coverDeepSeconds))
                           : 0.0f;
    const auto mix = [&](float a, float b) { return a + (b - a) * deep; };
    request.tint = {mix(opening.coverColor.r, opening.coverDeepColor.r), mix(opening.coverColor.g, opening.coverDeepColor.g),
                    mix(opening.coverColor.b, opening.coverDeepColor.b), opening.coverColor.a * amount};
    (void)world.GetUi().SubmitSprite(UiLayout::kSolidTexture, request);
}

// プレイヤーの模型を、この描画のフレームの時刻の表の姿に置く（当たりの体は出てくる所に立ったまま）。
void PlacePlayer(const Opening& opening, float seconds, uint64_t frameIndex) {
    const HIKARI::GameProjectTransform root = OpeningTable::PlayerAt(opening.state, seconds);
    ComponentLookup::ForEachGame<PlayerLook>([&](HIKARI::ObjectView, PlayerLook& look) {
        look.showRootFrame = frameIndex;
        look.showRoot = root;
    });
}

// クリップの区間の中の、クリップの進み（流す範囲と回数を入れる）。区間の後は最後の姿。
float ClipNormalized(const FinalClipCue& clip, const OpeningClipRange& range, float seconds) {
    const float progress = FinalPhaseRules::ClipProgress(clip, seconds);
    const float loops = static_cast<float>(std::max(1, range.loops));
    const float turns = progress * loops;
    const float local = turns >= loops ? 1.0f : turns - std::floor(turns);
    return VectorMath::Lerp(range.from, range.to, local);
}

// プレイヤーの模型へ、資産のクリップの区間（PlayerAnim.<クリップ>）を頼む。演技の間は、終わった区間も次の区間まで最後の
// 姿で持つ。演技が終われば外す（ふだんの姿へ混ぜて戻る）。
void DriveClip(Opening& opening, float ahead) {
    OpeningState& state = opening.state;
    const FinalClipCue* clip = Acting(state) ? FinalPhaseRules::ClipAt(state.playerClips, ahead, true) : nullptr;
    if (clip == nullptr && !state.playerClipShown)
        return;
    const size_t index = clip != nullptr ? static_cast<size_t>(clip - state.playerClips.items.data()) : 0u;
    ComponentLookup::ForEachGame<PlayerLook>([&](HIKARI::ObjectView, PlayerLook& look) {
        look.cinematicBlendOut = kClipBlendOutSeconds;
        look.cinematicAim = false;
        if (clip == nullptr) {
            look.cinematicClip.clear();
            return;
        }
        look.cinematicClip = clip->clip;
        look.cinematicNormalized = ClipNormalized(*clip, state.clipRanges[index], ahead);
    });
    state.playerClipShown = clip != nullptr;
}

// 速さの線の区間（Speed:<量>）の量：入っている区間のうち一番強いもの。区間の外は 0。
float SpeedAt(const OpeningState& state, float seconds) {
    float amount = 0.0f;
    for (size_t k = 0; k < state.speedClipCount; ++k) {
        const OpeningSpeedClip& clip = state.speedClips[k];
        if (seconds >= clip.start && seconds <= clip.start + clip.length)
            amount = std::max(amount, clip.amount);
    }
    return amount;
}

// 速さの線：区間の量へ実時間でならし、流れの中心を模型の動く向きに、守る楕円を模型の回りに置いて送る。
void SubmitSpeed(HIKARI::WorldView& world, Opening& opening, float unscaledSeconds) {
    OpeningState& state = opening.state;
    const float target = Acting(state) ? SpeedAt(state, state.showSeconds) : 0.0f;
    state.speed = std::max(0.0f, VectorMath::Approach(state.speed, target, opening.speedBlendSeconds, unscaledSeconds));
    if (target <= 0.0f && state.speed < kSpeedOff)
        state.speed = 0.0f;
    if (state.speed < kSpeedOff || !opening.speedProfile.IsSet())
        return;
    HIKARI::GameProjectCameraViewSnapshot snapshot{};
    CloudMountSpeedFxView view{};
    if (!CloudMountSpeedFx::ReadView(world, snapshot, view))
        return;
    float facing = 1.0f;
    const Vec3 heading = OpeningTable::PlayerHeading(state, state.showSeconds);
    if (VectorMath::Length(heading) > 0.0f) {
        float u = 0.5f, v = 0.5f;
        facing = CloudMountSpeedFx::HeadingOnScreen(opening.speedCenterLimit, view, heading, u, v);
        state.speedCenterU = u;
        state.speedCenterV = v;
    }
    CloudMountSpeedFxGuard guard;
    const Vec3 body = OpeningTable::PlayerAt(state, state.showSeconds).position;
    guard.enabled =
        opening.speedGuardRadius > 0.0f &&
        CloudMountSpeedFx::SphereOnScreen(view, body, opening.speedGuardRadius, guard.u, guard.v, guard.radius);
    const float amount = VectorMath::Clamp01(state.speed) * facing;
    if (amount > 0.0f)
        (void)CloudMountSpeedFx::Submit(world, std::string_view(opening.speedProfile.guid), kSpeedSource,
                                        kSpeedPriority, amount, state.speedCenterU, state.speedCenterV, guard);
}

// ゲームのカメラが向いておく所：プレイヤーの、舞台の前。
Vec3 Focus(const Opening& opening) {
    Vec3 focus = opening.state.focus;
    const Vec3 forward = BossMath::Forward(opening.state.stageYaw);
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

void UpdateOne(HIKARI::WorldView& world, Opening& opening, const HIKARI::FrameContext& frame) {
    OpeningState& state = opening.state;
    if (!state.pending || state.beat == OpeningBeat::None || state.beat == OpeningBeat::Failed)
        return;
    // 飛ばす入力を覚える（固定 tick の規則が使う）。
    if (OpeningRules::HoldsPlayer(opening) && opening.skippable && !opening.skipAction.empty() &&
        GameSession::ReadAction(world.GetInput(), opening.skipAction).pressed)
        state.skipRequested = true;
    const float dt = std::max(0.0f, frame.gameDt);
    const float rate = Rate(opening);
    if (state.beat == OpeningBeat::Show) {
        if (!BossCinematicShared::FollowSequence(
                world, state, dt, rate,
                "[Opening] 演出の資産の時刻が進みません（演出の機能が切ってある？）。ゲームの時間で流します"))
            state.showSeconds += dt * rate;
    } else if (state.beat == OpeningBeat::Settle) {
        state.showSeconds += dt * rate;
        state.settleClock += dt;
    }
    if (Acting(state))
        PlacePlayer(opening, state.showSeconds, frame.frameIndex);
    // 姿の層はエンジンの動画の更新が次のフレームに読むので、もう 1 歩先の時刻を頼む（締めの演出と同じ）。
    DriveClip(opening, state.showSeconds + dt * rate);
}

void LateOne(HIKARI::WorldView& world, Opening& opening, const HIKARI::FrameContext& frame) {
    OpeningState& state = opening.state;
    if (!state.pending)
        return;
    const float unscaled = std::max(0.0f, frame.unscaledDt);
    if (state.beat == OpeningBeat::Failed)
        state.coverClock += unscaled;
    SubmitCover(world, opening, CoverAmount(opening));
    if (state.beat == OpeningBeat::None || state.beat == OpeningBeat::Failed)
        return;
    const bool showing = Acting(state);
    BossCinematicShared::KeepFilmPose(world, state, showing);
    // レンズの効果（黒帯・ピント・動きのぼかし）：演技の間だけ。渡しの段から引っ込める。
    FinalPhaseLens::Submit(world, SettingsOf(opening), state.lens, state.showSeconds, showing, unscaled);
    SubmitSpeed(world, opening, unscaled);
    if (state.beat == OpeningBeat::Show || state.beat == OpeningBeat::Settle)
        state.focus = Focus(opening);
    // 飛ばした時は渡さない（すぐゲームのカメラ）。始めはゲームのカメラから引き継がない（覆いの下で始まる）ので、演技の
    // 初めから重み 0 で頼んでおく。
    if (state.skipped)
        return;
    FinalShowCamera::Handoff handoff;
    handoff.showing = state.beat == OpeningBeat::Show;
    handoff.settling = state.beat == OpeningBeat::Settle;
    handoff.filmValid = state.filmValid;
    handoff.filmEye = state.filmEye;
    handoff.filmTarget = state.filmTarget;
    handoff.filmFov = state.filmFov;
    handoff.settleClock = state.settleClock;
    handoff.settleSeconds = opening.settleSeconds;
    handoff.focus = state.focus;
    ComponentLookup::ForEachGame<Player>(
        [&](HIKARI::ObjectView, Player& player) { FinalShowCamera::Submit(handoff, player); });
}

// 霧を突き破る：区間の間、模型の動く向きの前で、霧を消し、外へ押し出す。着地：足元の霧を外へ 1 度押す。
void PreRenderOne(HIKARI::WorldView& world, HIKARI::ObjectView object, Opening& opening) {
    OpeningState& state = opening.state;
    if (!state.pending || !object.IsValid())
        return;
    bool accepted = true;
    const FinalCueTime& punch = state.cues[static_cast<size_t>(OpeningCue::Punch)];
    const bool punching = Acting(state) && punch.start >= 0.0f && state.showSeconds >= punch.start &&
                          state.showSeconds <= punch.start + punch.length;
    if (punching) {
        const uint32_t channels = ChannelBit(opening.fogChannel);
        const Vec3 heading = OpeningTable::PlayerHeading(state, state.showSeconds);
        const Vec3 at = VectorMath::Add(OpeningTable::PlayerAt(state, state.showSeconds).position,
                                        VectorMath::Scale(heading, opening.punchAhead));
        if (opening.punchAbsorb > 0.0f) {
            auto absorb = FluidSubmit::Push(HIKARI::GameProjectFluidInteractionKind::Force, at,
                                            opening.punchAbsorbRadius, Vec3{}, 0.0f, channels);
            absorb.absorption = std::min(opening.punchAbsorb, 1000.0f);
            FluidSubmit::Send(world, object.GetHandle(), kPunchAbsorbInstance, absorb, accepted);
        }
        if (opening.punchPush > 0.0f) {
            const auto push = FluidSubmit::Push(HIKARI::GameProjectFluidInteractionKind::Force, at,
                                                opening.punchPushRadius, Vec3{}, opening.punchPush, channels);
            FluidSubmit::Send(world, object.GetHandle(), kPunchPushInstance, push, accepted);
        }
    }
    // 霧を抜ける：区間の間、区間の始めに模型がいた所（霧の塊の面）で、霧を大きく消して外へ押し広げる。
    const FinalCueTime& breach = state.cues[static_cast<size_t>(OpeningCue::Burst)];
    if (Acting(state) && breach.start >= 0.0f && state.showSeconds >= breach.start &&
        state.showSeconds <= breach.start + breach.length) {
        const uint32_t channels = ChannelBit(opening.fogChannel);
        const Vec3 at =
            VectorMath::Add(OpeningTable::PlayerAt(state, breach.start).position,
                            VectorMath::Scale(OpeningTable::PlayerHeading(state, breach.start), opening.punchAhead));
        if (opening.burstAbsorb > 0.0f) {
            auto absorb = FluidSubmit::Push(HIKARI::GameProjectFluidInteractionKind::Force, at,
                                            opening.burstAbsorbRadius, Vec3{}, 0.0f, channels);
            absorb.absorption = std::min(opening.burstAbsorb, 1000.0f);
            FluidSubmit::Send(world, object.GetHandle(), kBurstAbsorbInstance, absorb, accepted);
        }
        if (opening.burstPush > 0.0f) {
            const auto push = FluidSubmit::Push(HIKARI::GameProjectFluidInteractionKind::Force, at,
                                                opening.burstPushRadius, Vec3{}, opening.burstPush, channels);
            FluidSubmit::Send(world, object.GetHandle(), kBurstPushInstance, push, accepted);
        }
    }
    if (!state.landPushPending)
        return;
    state.landPushPending = false;
    if (!state.acted[static_cast<size_t>(OpeningCue::Land)] || !(opening.landPush > 0.0f))
        return;
    Vec3 feet = OpeningTable::ToWorld(state, Vec3{0.0f, -state.feetDrop, 0.0f});
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView player, Player&) {
        HIKARI::GameProjectTransform transform{};
        if (player.GetWorldTransform(transform))
            feet = {transform.position.x, transform.position.y - state.feetDrop, transform.position.z};
    });
    const auto burst = FluidSubmit::Push(HIKARI::GameProjectFluidInteractionKind::Impulse, feet, opening.landPushRadius,
                                         Vec3{}, opening.landPush, ChannelBit(opening.landFogChannel));
    FluidSubmit::Send(world, object.GetHandle(), kLandPushInstance, burst, accepted);
}

} // namespace

void Update(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!GameSession::IsPlaying(frame))
        return;
    ComponentLookup::ForEachGame<Opening>(
        [&](HIKARI::ObjectView, Opening& opening) { UpdateOne(world, opening, frame); });
}

void Late(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!GameSession::IsPlaying(frame))
        return;
    ComponentLookup::ForEachGame<Opening>(
        [&](HIKARI::ObjectView, Opening& opening) { LateOne(world, opening, frame); });
}

void PreRender(HIKARI::WorldView& world, const HIKARI::FrameContext& frame) {
    if (!GameSession::IsPlaying(frame))
        return;
    ComponentLookup::ForEachGame<Opening>(
        [&](HIKARI::ObjectView object, Opening& opening) { PreRenderOne(world, object, opening); });
}

} // namespace Project_TD2_2::OpeningShow
