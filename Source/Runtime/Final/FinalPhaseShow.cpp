#include "FinalPhaseShow.h"

#include "FinalPhaseLens.h"

#include <algorithm>
#include <cmath>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Project/LightTypes.h"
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
#include "FinalCoilShow.h"
#include "FinalPhaseRules.h"
#include "SerpentArena.h"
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
// 目覚めのカットの、仮面の寄り：カットの間に寄る割合と、仮面に対するカメラの高さ (m。少し見上げる)。
constexpr float kFacePush = 0.1f;
constexpr float kFaceEyeLift = -0.28f;
// ひょうたんの口の灯：強まる・消えるならし (秒)、目覚めた瞬間の閃きが引く秒、口から前へ出す距離 (m)、ゆらぎの幅。
constexpr float kLightInSeconds = 0.06f;
constexpr float kLightOutSeconds = 0.3f;
constexpr float kLightBurstSeconds = 0.16f;
constexpr float kLightAhead = 0.28f;
constexpr float kLightFlicker = 0.09f;

void DrivePlayer(FinalPhase& final, float ahead) {
    FinalPhaseState& state = final.state;
    const bool driving = Acting(state) || PlayerClipRemains(state, ahead);
    // 咆哮で吹き飛ぶ間（足が浮いてから）は、演出のクリップを外す：吹っ飛び・着地・起き上がりを、プレイヤーのふだんの動きで
    // 見せる（外さないと、にらんでいた立ち姿のまま、体が放物線の上を運ばれる）。
    const bool blown = state.beat == FinalBeat::Settle && state.blast && state.blastThrown;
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

// プレイヤーの体の中心（見つからなければ偽）。
bool PlayerCenter(Vec3& center, Vec3& facing) {
    bool found = false;
    ComponentLookup::ForEachGame<Player>([&](HIKARI::ObjectView object, Player& player) {
        HIKARI::GameProjectTransform transform{};
        if (found || !object.GetWorldTransform(transform))
            return;
        found = true;
        center = transform.position;
        facing = BossMath::FlatNormalize(PlayerRules::GetFacing(player), {0.0f, 0.0f, 1.0f});
    });
    return found;
}

// 見えている大蛇の頭の真ん中（大蛇がいなければ、ゲームのカメラが向いておく所）。
Vec3 SerpentFace(const FinalPhase& final) {
    Vec3 face = final.state.focus;
    ComponentLookup::ForEachGame<Serpent>([&](HIKARI::ObjectView, Serpent& serpent) {
        if (serpent.state.mode != SerpentMode::Hidden)
            face = SerpentArena::FaceCenter(serpent);
    });
    return face;
}

// 咆哮で吹き飛ぶカット：着く所のさらに内の低い所（規則が決めた blastEye）から、長いレンズで、こちらへ飛んで来る
// プレイヤーと、その向こうに大きく吠える頭の間を見る。
void ShowBlast(FinalPhase& final, float dt) {
    FinalPhaseState& state = final.state;
    if (state.beat != FinalBeat::Settle || !state.blast || state.blastPlaced)
        return;
    Vec3 center{};
    Vec3 facing{};
    if (!PlayerCenter(center, facing))
        return;
    const Vec3 toPlayer = VectorMath::Normalize(VectorMath::Difference(center, state.blastEye), state.blastLook);
    const Vec3 toFace = VectorMath::Normalize(VectorMath::Difference(SerpentFace(final), state.blastEye), toPlayer);
    const Vec3 look = VectorMath::Normalize(
        VectorMath::Lerp(toPlayer, toFace, VectorMath::Clamp01(final.finalBlastCameraHeadShare)), toPlayer);
    state.blastLook =
        state.blastFramed
            ? VectorMath::Normalize(
                  VectorMath::Lerp(state.blastLook, look, VectorMath::ExpFollow(dt, final.finalBlastCameraAimSeconds)),
                  look)
            : look;
    state.blastFramed = true;
    state.blastTarget = BossMath::Add(state.blastEye, BossMath::Mul(state.blastLook, 10.0f));
    state.blastFov = final.finalBlastCameraFov * VectorMath::kRadiansPerDegree;
}

// ひょうたんの目覚めのカット（吹き飛ぶカットの後。規則が、戦いを始める所へプレイヤーを置いてから）：
//  1) 仮面の寄り（この間に、ひょうたんが背中から手へ移る）
//  2) 構えたひょうたんの口へ寄る（まわりが暗く沈み、口へ光が集まる）
//  3) 目覚めた瞬間に、プレイヤーの後ろの離れた低い所へ切る（光の向こうで、大蛇が見据えている）
void ShowAwaken(FinalPhase& final) {
    FinalPhaseState& state = final.state;
    const float length = FinalPhaseRules::AwakenLength(final);
    if (state.beat != FinalBeat::Settle || length <= 0.0f || !state.blastPlaced)
        return;
    const float clock = std::max(state.settleClock - FinalPhaseRules::AwakenStart(final), 0.0f);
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
    // 構えの姿は、ゲームのカメラへ混ぜ始める所まで。
    if (clock < length) {
        ComponentLookup::ForEachGame<PlayerLook>([&](HIKARI::ObjectView, PlayerLook& look) {
            look.cinematicBlendOut = final.finalClipBlendOutSeconds;
            look.cinematicAim = true;
            look.cinematicClip = final.finalAwakenClip.empty() ? look.attackClip : final.finalAwakenClip;
            look.cinematicNormalized = VectorMath::Lerp(final.finalAwakenClipFrom, final.finalAwakenClipTo, u);
        });
        state.playerClipShown = true;
    }
    Vec3 center{};
    Vec3 facing{0.0f, 0.0f, 1.0f};
    if (!holding || !PlayerCenter(center, facing))
        return;
    const float ignite = std::min(final.finalAwakenIgniteSeconds, length);
    const float faceUntil = std::min(std::max(final.finalAwakenFaceSeconds, 0.0f), ignite);
    if (!state.awakenIgnited && clock < faceUntil) {
        const Vec3 right{-facing.z, 0.0f, facing.x};
        const Vec3 mask = BossMath::Add(center, {0.0f, final.finalAwakenFaceHeight, 0.0f});
        const float away = final.finalAwakenFaceFront * (1.0f - kFacePush * VectorMath::Smoothstep(clock / faceUntil));
        state.awakenTarget = mask;
        state.awakenEye =
            BossMath::Add(BossMath::Add(mask, BossMath::Mul(facing, away)),
                          BossMath::Add(BossMath::Mul(right, final.finalAwakenFaceSide), {0.0f, kFaceEyeLift, 0.0f}));
        state.awakenFov = final.finalAwakenFaceFov * VectorMath::kRadiansPerDegree;
        state.awakenCut = true;
        return;
    }
    // 目覚めるまで：口へ光が集まり、まわりが暗く沈む。
    if (!state.awakenIgnited) {
        const float gathering = VectorMath::Smoothstep((clock - faceUntil) / std::max(ignite - faceUntil, 0.05f));
        ComponentLookup::ForEachGame<GourdShot>([&](HIKARI::ObjectView, GourdShot& shot) {
            if (final.finalAwakenGather > 0.0f)
                GourdShotVisuals::RequestGather(shot, final.finalAwakenGather * (0.35f + 0.65f * gathering));
            GourdShotVisuals::RequestHush(shot, final.finalAwakenHush * VectorMath::Smoothstep(gathering * 2.0f));
        });
    }
    // カメラの枠（狙う所と、プレイヤーの前の向き）は、寄りの始めに決めて動かさない（構えの体の揺れで、カメラが揺れない）。
    if (!state.awakenFramed) {
        state.awakenFramed = true;
        state.awakenFront = facing;
        state.awakenCenter = BossMath::Add(VectorMath::Lerp(held, mouth, 0.5f), {0.0f, final.finalAwakenTargetHeight, 0.0f});
    }
    state.awakenCut = true;
    const Vec3 front = state.awakenFront;
    // プレイヤーの右（前が +Z の時に −X）。
    const Vec3 right{-front.z, 0.0f, front.x};
    state.awakenFov = final.finalAwakenCameraFov * VectorMath::kRadiansPerDegree;
    // 目覚めた後：プレイヤーの後ろの離れた低い所から、長いレンズで、ひょうたんの光の向こうに、見据える大蛇を大きく望む（切って
    // 入り、押しのける波に押されるように少し下がる）。
    if (final.finalAwakenHeroShot && state.awakenIgnited) {
        const float v = VectorMath::Clamp01((clock - ignite) / std::max(length - ignite, 1.0e-3f));
        const float back = final.finalAwakenHeroBack + final.finalAwakenHeroPull * (1.0f - (1.0f - v) * (1.0f - v));
        // カメラの枠は、ひょうたんから大蛇の頭への水平の向きで取る（プレイヤーの肩越しに、その先の大蛇が入る。プレイヤーの体の
        // 向きで取ると、大蛇が横にいる時に画から外れる）。
        const Vec3 face = SerpentFace(final);
        const Vec3 ahead = BossMath::FlatNormalize(VectorMath::Difference(face, state.awakenCenter), front);
        const Vec3 aside{-ahead.z, 0.0f, ahead.x};
        state.awakenEye = BossMath::Add(BossMath::Add(BossMath::Add(state.awakenCenter, BossMath::Mul(ahead, -back)),
                                                      BossMath::Mul(aside, final.finalAwakenHeroSide)),
                                        {0.0f, final.finalAwakenHeroHeight, 0.0f});
        state.awakenEye.y = std::max(state.awakenEye.y, state.awakenFloor);
        // 見る向きは、プレイヤーの体への向きと大蛇の頭への向きの間（割合 finalAwakenHeroAim）：手前にプレイヤー、奥に大蛇が入る。
        const Vec3 toBody = VectorMath::Normalize(VectorMath::Difference(center, state.awakenEye), front);
        const Vec3 toHead = VectorMath::Normalize(VectorMath::Difference(face, state.awakenEye), front);
        const Vec3 view = VectorMath::Normalize(
            VectorMath::Lerp(toBody, toHead, VectorMath::Clamp01(final.finalAwakenHeroAim)), front);
        state.awakenTarget = BossMath::Add(state.awakenEye, BossMath::Mul(view, 10.0f));
        state.awakenFov = final.finalAwakenHeroFov * VectorMath::kRadiansPerDegree;
        return;
    }
    const float push = VectorMath::Smoothstep((clock - faceUntil) / std::max(ignite - faceUntil, 0.05f));
    const float away = final.finalAwakenCameraFront - final.finalAwakenCameraPush * push;
    state.awakenTarget = state.awakenCenter;
    state.awakenEye = BossMath::Add(BossMath::Add(BossMath::Add(state.awakenCenter, BossMath::Mul(front, away)),
                                                  BossMath::Mul(right, final.finalAwakenCameraSide)),
                                    {0.0f, final.finalAwakenCameraHeight, 0.0f});
}

// ひょうたんの口の灯：光が集まる間に強まり、目覚めた瞬間に大きく閃いて、ゲームのカメラへ混ぜ終わるまでに消える。まわりの物
// （手・仮面・服・地面）を本当に照らす。
void UpdateAwakenLight(HIKARI::WorldView& world, FinalPhase& final, float dt) {
    FinalPhaseState& state = final.state;
    float wanted = 0.0f;
    float follow = kLightOutSeconds;
    if (state.beat == FinalBeat::Settle && state.blastPlaced && FinalPhaseRules::AwakenLength(final) > 0.0f) {
        const float clock = state.settleClock - FinalPhaseRules::AwakenStart(final);
        const float ignite = std::min(final.finalAwakenIgniteSeconds, FinalPhaseRules::AwakenLength(final));
        const float faceUntil = std::min(std::max(final.finalAwakenFaceSeconds, 0.0f), ignite);
        follow = kLightInSeconds;
        if (state.awakenIgnited) {
            const float after = std::max(clock - ignite, 0.0f);
            wanted =
                1.0f + (std::max(final.finalAwakenLightBurst, 1.0f) - 1.0f) * std::exp(-after / kLightBurstSeconds);
        } else {
            const float gathering = VectorMath::Clamp01((clock - faceUntil) / std::max(ignite - faceUntil, 0.05f));
            wanted = gathering * gathering;
        }
    }
    state.awakenLight = wanted > state.awakenLight && state.awakenIgnited
                            ? wanted
                            : VectorMath::Approach(state.awakenLight, wanted, follow, dt);
    const bool lit = state.awakenLight > 0.004f && !state.skipped;
    if (!lit)
        state.awakenLight = 0.0f;
    if ((!lit && !state.awakenLit) || !final.finalAwakenLightObject.IsAlive())
        return;
    const HIKARI::ObjectView light = world.FindObject(HIKARI::Extend::HandleOf(final.finalAwakenLightObject));
    if (!light.IsValid())
        return;
    state.awakenLit = lit;
    // 炎のように、明るさが細かく揺らぐ。
    const float t = state.settleClock;
    const float flicker = 1.0f + kLightFlicker * (0.6f * std::sin(t * 31.0f) + 0.4f * std::sin(t * 53.0f + 1.3f));
    ComponentLookup::ForEachGame<Gourd>([&](HIKARI::ObjectView, Gourd& gourd) {
        const Vec3 out = VectorMath::Normalize(VectorMath::Difference(gourd.drawMouthPosition, gourd.drawPosition),
                                               {0.0f, 1.0f, 0.0f});
        HIKARI::GameProjectTransform transform{};
        transform.position = BossMath::Add(gourd.drawMouthPosition, BossMath::Mul(out, kLightAhead));
        transform.scale = {1.0f, 1.0f, 1.0f};
        (void)light.SetWorldTransform(transform);
    });
    HIKARI::GameProjectLightPatch patch{};
    patch.fieldMask = static_cast<uint32_t>(HIKARI::GameProjectLightPatchField::Enabled) |
                      static_cast<uint32_t>(HIKARI::GameProjectLightPatchField::Color) |
                      static_cast<uint32_t>(HIKARI::GameProjectLightPatchField::Intensity);
    patch.enabled = lit ? 1u : 0u;
    patch.color = {final.finalAwakenLightColor.r, final.finalAwakenLightColor.g, final.finalAwakenLightColor.b};
    patch.intensity = std::max(final.finalAwakenLightIntensity, 0.0f) * state.awakenLight * flicker;
    (void)light.GetLight().ApplyPatch(patch);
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
    ShowBlast(final, dt);
    ShowAwaken(final);
    UpdateAwakenLight(world, final, dt);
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
