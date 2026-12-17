#include "FinalPhaseShow.h"

#include "FinalPhaseLens.h"

#include <algorithm>
#include <cmath>

#include "HIKARI/Extend/World.h"
#include "../Audio/ShowSoundDuck.h"
#include "../Boss/BossComponent.h"
#include "../Boss/BossMath.h"
#include "../Boss/BossShowPlayback.h"
#include "../BossBody/BossBodyComponent.h"
#include "../BossBody/BossCinematicShared.h"
#include "../Common/ComponentLookup.h"
#include "../Common/FixedTick.h"
#include "../Common/VectorMath.h"
#include "../Gourd/GourdComponent.h"
#include "../Gourd/GourdRules.h"
#include "../Gourd/GourdShotComponent.h"
#include "../Gourd/GourdShotVisuals.h"
#include "../Player/Player.h"
#include "../Player/PlayerLook.h"
#include "../Player/PlayerRules.h"
#include "FinalPhaseRules.h"
#include "FinalCoilShow.h"
#include "SerpentComponent.h"

namespace Project_TD2_2::FinalPhaseShow {
namespace {

using Vec3 = HIKARI::GameProjectFloat3;

// 演技（Show）か渡し（Settle）で、飛ばしていない間：クリップを頼み、資産の時刻で見た目を決める。
bool Acting(const FinalPhaseState& state) {
    return (state.beat == FinalBeat::Show || state.beat == FinalBeat::Settle) && !state.skipped;
}

// 済み（Done）の後も、プレイヤーのクリップの区間が残っている間（雲に乗った後の区間を最後まで流す）。
bool PlayerClipRemains(const FinalPhaseState& state, float seconds) {
    return state.beat == FinalBeat::Done && !state.skipped &&
           FinalPhaseRules::ClipAt(state.playerClips, seconds, false) != nullptr;
}

// ゲームのカメラが向いておく所：大蛇が出ていればその頭、いなければプレイヤーの前 finalCameraFocusDistance。
Vec3 Focus(const FinalPhase& final) {
    bool found = false;
    Vec3 focus = final.state.focus;
    ComponentLookup::ForEachGame<Serpent>([&](HIKARI::ObjectView, Serpent& serpent) {
        if (!found && serpent.state.mode != SerpentMode::Hidden) {
            found = true;
            focus = serpent.state.headPosition;
        }
    });
    if (found)
        return focus;
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView object, Player& player) {
        HIKARI::GameProjectTransform transform{};
        if (found || !object.GetWorldTransform(transform))
            return;
        found = true;
        const Vec3 facing = BossMath::FlatNormalize(PlayerRules::GetFacing(player),
                                                    FinalPhaseRules::StageDirection(final, {0.0f, 0.0f, -1.0f}));
        focus = BossMath::Add(transform.position, BossMath::Mul(facing, final.finalCameraFocusDistance));
    });
    return focus;
}

// 演出のクリップの間、手に持ったひょうたんの口を向ける先を頼む（向けるのは PlayerLook。手に持っていない間は効かない）：
// 注ぐクリップでは、体から見てひょうたんのある側の地面（finalPourTilt だけ下）、ほかはボスの胸（最後の一発）。
void AimGourd(const FinalPhase& final, const PlayerLook& look, HIKARI::ObjectView player) {
    HIKARI::GameProjectTransform body{};
    if (!player.GetWorldTransform(body))
        return;
    const Vec3 chest = FinalPhaseRules::StageToWorld(final, {0.0f, final.finalShotChestHeight, 0.0f});
    const bool pouring = !look.pourClip.empty() && look.cinematicClip == look.pourClip;
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView, Gourd& gourd) {
        if (!pouring) {
            GourdRules::SetAimOverride(gourd, VectorMath::Difference(chest, gourd.drawPosition));
            return;
        }
        const Vec3 away = VectorMath::Difference(gourd.drawPosition, body.position);
        const Vec3 out = VectorMath::Normalize({away.x, 0.0f, away.z}, {0.0f, 0.0f, 1.0f});
        GourdRules::SetAimOverride(gourd, {out.x, -final.finalPourTilt, out.z});
    });
}

// プレイヤーの模型へ、資産のクリップの区間（PlayerAnim.<クリップ>）を頼む。演技の間は終わった区間も次の区間まで最後の
// 姿で持ち、渡しと済みの後は区間の中だけ流す（区間が終われば、ふだんの姿＝雲の上へ混ぜて戻る）。
// 吹き飛ぶ時に、にらんでいた姿から吹っ飛びの姿へ混ぜる長さ (秒)。
constexpr float kBlownBlendSeconds = 0.1f;

void DrivePlayer(FinalPhase& final, float ahead) {
    FinalPhaseState& state = final.state;
    const bool driving = Acting(state) || PlayerClipRemains(state, ahead);
    // 咆哮で吹き飛ぶ間（足が浮いてから）は、演出のクリップを外す：吹っ飛び・着地・起き上がりを、プレイヤーのふだんの動きで
    // 見せる（外さないと、にらんでいた立ち姿のまま、体が放物線の上を運ばれる）。
    const bool blown = state.beat == FinalBeat::Settle && state.blast && state.blastLifted;
    const FinalClipCue* clip =
        driving && !blown ? FinalPhaseRules::ClipAt(state.playerClips, ahead, state.beat == FinalBeat::Show) : nullptr;
    if (clip == nullptr && !state.playerClipShown)
        return;
    ComponentLookup::ForEachGame<PlayerLook>([&](HIKARI::ObjectView object, PlayerLook& look) {
        look.cinematicBlendOut = blown ? std::min(final.finalClipBlendOutSeconds, kBlownBlendSeconds) : final.finalClipBlendOutSeconds;
        look.cinematicAim = clip != nullptr;
        if (clip == nullptr) {
            look.cinematicClip.clear();
            return;
        }
        look.cinematicClip = clip->clip;
        look.cinematicNormalized = FinalPhaseRules::ClipProgress(*clip, ahead);
        AimGourd(final, look, object);
    });
    state.playerClipShown = clip != nullptr;
}

// ひょうたんの目覚めのカット（吹き飛んだ先のカットの後）：プレイヤーに、ひょうたんを両手で胸の前に持つ姿をさせ、口へ
// 煙と火の粉を集め、カメラを前の低い所に置いて寄せる。カメラの枠（体の中心と前の向き）は、カットの始めに決めて動かさ
// ない（クリップの体の揺れで、カメラが揺れない）。
void ShowAwaken(FinalPhase& final) {
    FinalPhaseState& state = final.state;
    const float length = FinalPhaseRules::AwakenLength(final);
    const float clock = state.settleClock - FinalPhaseRules::AwakenStart(final);
    if (state.beat != FinalBeat::Settle || length <= 0.0f || clock < -final.finalAwakenHoldLeadSeconds || clock >= length)
        return;
    // カットの少し前から、構えの姿にしておく（遠くから撮っている間に、ひょうたんが背中から手へ移る）。
    const float u = VectorMath::Clamp01(clock / length);
    Vec3 mouth{};
    Vec3 held{};
    bool holding = false;
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView, Gourd& gourd) {
        // 口は大蛇の頭へ向ける（向けるのは PlayerLook。手に持っている間だけ効く）。
        GourdRules::SetAimOverride(gourd, VectorMath::Difference(state.focus, gourd.drawPosition));
        mouth = gourd.drawMouthPosition;
        held = gourd.drawPosition;
        holding = true;
    });
    ComponentLookup::ForEachGame<PlayerLook>([&](HIKARI::ObjectView, PlayerLook& look) {
        look.cinematicBlendOut = final.finalClipBlendOutSeconds;
        look.cinematicAim = true;
        look.cinematicClip = final.finalAwakenClip.empty() ? look.attackClip : final.finalAwakenClip;
        look.cinematicNormalized = VectorMath::Lerp(final.finalAwakenClipFrom, final.finalAwakenClipTo, u);
    });
    state.playerClipShown = true;
    if (clock < 0.0f || !holding)
        return;
    if (!state.awakenIgnited && final.finalAwakenGather > 0.0f)
        ComponentLookup::ForEachGame<GourdShot>([&](HIKARI::ObjectView, GourdShot& shot) {
            GourdShotVisuals::RequestGather(shot, final.finalAwakenGather * (0.4f + 0.6f * VectorMath::Smoothstep(u * 2.0f)));
        });
    // カメラの枠（狙う所と、プレイヤーの前の向き）は、カットの始めに決めて動かさない（構えの体の揺れで、カメラが揺れない）。
    if (!state.awakenFramed) {
        ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView, Player& player) {
            if (state.awakenFramed)
                return;
            state.awakenFramed = true;
            state.awakenFront = BossMath::FlatNormalize(PlayerRules::GetFacing(player), {0.0f, 0.0f, 1.0f});
        });
        if (!state.awakenFramed)
            return;
        state.awakenCenter = BossMath::Add(VectorMath::Lerp(held, mouth, 0.5f), {0.0f, final.finalAwakenTargetHeight, 0.0f});
    }
    const Vec3 front = state.awakenFront;
    // プレイヤーの右（前が +Z の時に −X）。
    const Vec3 right{-front.z, 0.0f, front.x};
    state.awakenFov = final.finalAwakenCameraFov * VectorMath::kRadiansPerDegree;
    // 目覚めた後：プレイヤーの背の低い所から、ひょうたんの光の向こうに大蛇を望む（切って入り、押しのける波に押されるように
    // 少し下がる）。
    if (final.finalAwakenHeroShot && state.awakenIgnited) {
        const float ignite = std::min(final.finalAwakenIgniteSeconds, length);
        const float v = VectorMath::Clamp01((clock - ignite) / std::max(length - ignite, 1.0e-3f));
        const float back = final.finalAwakenHeroBack + final.finalAwakenHeroPull * (1.0f - (1.0f - v) * (1.0f - v));
        // カメラの枠は、ひょうたんから大蛇の頭への水平の向きで取る（プレイヤーの肩越しに、その先の大蛇が入る。プレイヤーの体の
        // 向きで取ると、大蛇が横にいる時に画から外れる）。
        const Vec3 ahead = BossMath::FlatNormalize(VectorMath::Difference(state.focus, state.awakenCenter), front);
        const Vec3 aside{-ahead.z, 0.0f, ahead.x};
        state.awakenEye = BossMath::Add(BossMath::Add(BossMath::Add(state.awakenCenter, BossMath::Mul(ahead, -back)),
                                                      BossMath::Mul(aside, final.finalAwakenHeroSide)),
                                        {0.0f, final.finalAwakenHeroHeight, 0.0f});
        // 見る向きは、ひょうたんへの向きと大蛇の頭への向きの間（割合 finalAwakenHeroAim）：手前にプレイヤー、奥に大蛇が入る。
        const Vec3 toGourd = VectorMath::Normalize(VectorMath::Difference(state.awakenCenter, state.awakenEye), front);
        const Vec3 toHead = VectorMath::Normalize(VectorMath::Difference(state.focus, state.awakenEye), front);
        const Vec3 view = VectorMath::Normalize(VectorMath::Lerp(toGourd, toHead, VectorMath::Clamp01(final.finalAwakenHeroAim)), front);
        state.awakenTarget = BossMath::Add(state.awakenEye, BossMath::Mul(view, 10.0f));
        state.awakenFov = final.finalAwakenHeroFov * VectorMath::kRadiansPerDegree;
        return;
    }
    const float away = final.finalAwakenCameraFront - final.finalAwakenCameraPush * VectorMath::Smoothstep(u);
    state.awakenTarget = state.awakenCenter;
    state.awakenEye = BossMath::Add(BossMath::Add(BossMath::Add(state.awakenCenter, BossMath::Mul(front, away)),
                                                  BossMath::Mul(right, final.finalAwakenCameraSide)),
                                    {0.0f, final.finalAwakenCameraHeight, 0.0f});
}

} // namespace

void Update(HIKARI::WorldView& world, FinalPhase& final, float seconds) {
    FinalPhaseState& state = final.state;
    if (state.beat == FinalBeat::None)
        return;
    const float dt = std::max(0.0f, seconds);
    const float rate = BossShowPlayback::ClampRate(final.finalPlaybackRate);
    switch (state.beat) {
    case FinalBeat::Show:
        if (!BossCinematicShared::FollowSequence(
                world, state, dt, rate,
                "[FinalPhase] 演出の資産の時刻が進みません（演出の機能が切ってある？）。ゲームの時間で流します"))
            state.showSeconds += dt * rate;
        break;
    case FinalBeat::Settle:
        state.showSeconds += dt * rate;
        state.settleClock += dt;
        break;
    case FinalBeat::Done:
        // 雲に乗った後のプレイヤーのクリップの区間が残っている間は、時計を進め続ける。
        if (PlayerClipRemains(state, state.showSeconds))
            state.showSeconds += dt * rate;
        break;
    default: break;
    }
    BossCinematicShared::KeepFilmPose(world, state, state.beat == FinalBeat::Show && !state.skipped);
    // レンズの効果（黒帯・ピント・動きのぼかし）：演技の間だけ。渡しの段で引っ込める（咆哮で吹き飛ばす時は、吹き飛んだ先の
    // カットと目覚めのカットが終わるまで出しておく）。
    const bool cuts = state.beat == FinalBeat::Settle && state.blast &&
                      state.settleClock < FinalPhaseRules::AwakenStart(final) + FinalPhaseRules::AwakenLength(final);
    // 島の上の戦いの半ばの、巻き付きの見せ方の間は、黒帯だけを出す（演出の時計は止まっているので、区間は読まない）。
    const bool coil = state.beat == FinalBeat::Fight && FinalCoilShow::Holding(final);
    FinalPhaseLens::Submit(world, FinalPhaseLens::SettingsOf(final), state.lens, coil ? -1.0f : state.showSeconds,
                           coil || ((state.beat == FinalBeat::Show || cuts) && !state.skipped), dt);
    // 演技の間（咆哮で吹き飛ばす時は、目覚めのカットまで）だけ、曲と環境の音を下げる（イベント区間「Duck.Music」
    // 「Duck.Ambient」。吹き飛ばしの間も演出の時刻は進むので、区間はその先へ置ける）。飛ばした・演技の外では元へ戻す。
    ShowSoundDuck::Request duck{};
    if ((state.beat == FinalBeat::Show || cuts) && !state.skipped)
        for (size_t k = 0; k < state.duckCount; ++k) {
            const HIKARI::GameProjectSequenceEventClip& clip = state.duckClips[k];
            ShowSoundDuck::Add(duck, clip.name, clip.startSeconds, clip.durationSeconds, state.showSeconds);
        }
    ShowSoundDuck::Apply(duck);
    if (state.beat != FinalBeat::Done || final.testFaceSerpent)
        state.focus = Focus(final);
    // 姿の層はエンジンの動画の更新が次のフレームに読むので、もう 1 歩先の時刻を頼む（変わり目の演出と同じ）。
    DrivePlayer(final, state.showSeconds + dt * rate);
    ShowAwaken(final);
}

void DriveBoss(BossBody& look, FinalPhase* final, float seconds) {
    if (final == nullptr)
        return;
    FinalPhaseState& state = final->state;
    const float ahead =
        state.showSeconds + std::max(0.0f, seconds) * BossShowPlayback::ClampRate(final->finalPlaybackRate);
    const FinalClipCue* clip = Acting(state) ? FinalPhaseRules::ClipAt(state.bossClips, ahead, true) : nullptr;
    if (clip == nullptr && !state.bossClipShown)
        return;
    look.anim.cinematicBlendOut = final->finalClipBlendOutSeconds;
    if (clip == nullptr) {
        look.anim.cinematicClip.clear();
        state.bossClipShown = false;
        return;
    }
    look.anim.cinematicClip = clip->clip;
    look.anim.cinematicNormalized = FinalPhaseRules::ClipProgress(*clip, ahead);
    state.bossClipShown = true;
}

bool FallingFeet(const FinalPhase& final, float seconds, HIKARI::GameProjectTransform& out) {
    const FinalPhaseRules::Fall fall = FinalPhaseRules::FallAt(final, seconds);
    if (!fall.active)
        return false;
    // 舞台の空間で、足元から finalFallPivotHeight 上を中心に、X 軸回りに後ろ（頭が −Z）へ倒す。足元は中心から
    // (0, −h cos, h sin) の所（頭が後ろへ倒れるほど、足は前へ振れる）。
    const float h = final.finalFallPivotHeight;
    const float c = std::cos(fall.angle);
    const float s = std::sin(fall.angle);
    const Vec3 local{fall.offset.x, fall.offset.y + h - h * c, fall.offset.z + h * s};
    out = {};
    out.position = FinalPhaseRules::StageToWorld(final, local);
    const HIKARI::GameProjectQuaternion tilt{-std::sin(fall.angle * 0.5f), 0.0f, 0.0f, std::cos(fall.angle * 0.5f)};
    out.rotation = BossMath::Multiply(BossMath::YawRotation(final.state.yaw), tilt);
    out.scale = {1.0f, 1.0f, 1.0f};
    return true;
}

void PlaceFalling(HIKARI::WorldView& world, const Boss& boss, BossBody& look, const FinalPhase* final) {
    if (!FinalPhaseRules::Pinned(final) || final->state.skipped || !boss.animBodyObject.IsAlive())
        return;
    HIKARI::GameProjectTransform feet{};
    if (!FallingFeet(*final, final->state.showSeconds, feet))
        return;
    const HIKARI::ObjectView object = world.FindObject(HIKARI::Extend::HandleOf(boss.animBodyObject));
    if (!object.IsValid())
        return;
    feet.scale = {boss.animBodyScale, boss.animBodyScale, boss.animBodyScale};
    (void)object.SetWorldTransform(feet);
    look.anim.placed = feet;
}

void Stop(HIKARI::WorldView& world, FinalPhase& final) {
    (void)world;
    FinalPhaseState& state = final.state;
    if (state.playerClipShown) {
        ComponentLookup::ForEachGame<PlayerLook>(
            [&](HIKARI::ObjectView, PlayerLook& look) { look.cinematicClip.clear(); });
        state.playerClipShown = false;
    }
    state.bossClipShown = false;
}

} // namespace Project_TD2_2::FinalPhaseShow
