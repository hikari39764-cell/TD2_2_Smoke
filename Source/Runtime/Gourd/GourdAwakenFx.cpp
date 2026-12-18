#include "GourdAwakenFx.h"

#include <algorithm>
#include <cmath>
#include <string_view>

#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Project/CameraViewSnapshot.h"
#include "../Common/FieldValues.h"
#include "../Common/FixedTick.h"
#include "../Common/VectorMath.h"
#include "GourdRules.h"
#include "GourdShotRules.h"

namespace Project_TD2_2::GourdAwakenFx {
namespace {

// 効果の送り手の番号と優先度。全画面の効果（Action Post）は、優先度のいちばん高い 1 つしか掛からない：陽炎だけの間は、
// 吸い込みの効果（5）より下にして譲り、寄り・輪・閃き・流れがある間は、その上（ボスの演出の白黒の閃き 10 より下）にする。
constexpr uint64_t kSource = 0x544432470Bull;
constexpr int32_t kIdlePriority = 3;
constexpr int32_t kActivePriority = 7;
// これより弱ければ送らない。
constexpr float kFloor = 0.004f;
// 毎フレーム送る値の置き場所（GourdAwaken.hposteffect の params と同じ）。
constexpr uint32_t kHitFeelSlot = 0u;
constexpr uint32_t kHushSlot = 3u;
constexpr uint32_t kPunchSlot = 4u;
constexpr uint32_t kAuraColorSlot = 5u;
constexpr uint32_t kFlashColorSlot = 14u;
constexpr uint32_t kAuraSlot = 7u;
// 色は、置き場所の x・y・z だけを送る（w は、効果の資産の項目）。
constexpr uint32_t kColorChannels = 7u;
// 火を吸った後の色と強さへ寄る・戻る速さ（1/秒）。
constexpr float kFireRise = 6.0f;
constexpr float kFireFall = 2.5f;
constexpr uint32_t kMouthSlot = 8u;
constexpr uint32_t kPulseSlot = 9u;
constexpr uint32_t kHitSlot = 10u;
constexpr uint32_t kAllChannels = 15u;
// 命中の押し（x）と命中の閃き（w）だけを送る（y・z は、効果の資産の項目）。
constexpr uint32_t kPunchChannels = 1u | 8u;
// ひょうたんの模型に付ける面の分類（GourdAwaken.hlsl の kGourdGroup と同じ。全画面の効果が、ひょうたんの画素を見分ける）。
constexpr uint32_t kGourdPostGroup = 1u << 4u;
// 内の光を立ち上げる・引く速さ（1/秒）。
constexpr float kAuraRise = 9.0f;
constexpr float kAuraFall = 2.2f;
// 画面の上のひょうたんの半径：高さの半分に対する割合（少し大きめに取る。効果は、この外の画素を調べない）。
constexpr float kGourdRadiusShare = 0.6f;
// UV を収める範囲（画面の外も取る。効果の資産の項目の範囲と同じ）。
constexpr float kUvMinimum = -2.0f;
constexpr float kUvMaximum = 3.0f;
// 寄りを立ち上げる・引く速さ（1/秒）。
constexpr float kPullRise = 9.0f;
constexpr float kPullFall = 14.0f;
// まわりの沈みを立ち上げる・引く速さ（1/秒。目覚めた瞬間に、光と一緒に戻る）。
constexpr float kHushRise = 5.0f;
constexpr float kHushFall = 5.0f;
// すぼまる輪：始めの半径（画面の高さを 1）と、現れる時に強さを立ち上げる割合。
constexpr float kGatherStartRadius = 0.75f;
constexpr float kGatherFadeInShare = 0.2f;
// 目覚めた合図の一拍の、撃った時の一拍に対する強さ。
constexpr float kIgniteScale = 2.0f;
// 命中の一枚を見せ終わってから、元の画へ戻る秒。
constexpr float kHitFrameFade = 0.02f;
// 閃きは、一拍の始めのこの割合の間だけ。
constexpr float kFlashShare = 0.34f;
// 撃った後に陽炎が強まる分（陽炎の強さへ足す量）と、引くまでの秒。演出が頼んだ吸い込みに対する陽炎の割合。
constexpr float kHeatHaze = 1.0f;
constexpr float kHeatSeconds = 1.4f;
constexpr float kShowHazeShare = 0.5f;
// カメラの画角が取れない時の縦の画角（ラジアン）。
constexpr float kFallbackFov = 0.87f;

// 世界の点を、場面の描画範囲の中の UV へ写す。カメラの前に無い・写せない時は false（u・v は変えない）。
bool Project(HIKARI::WorldView& world, HIKARI::GameProjectFloat3 point, float& u, float& v) {
    HIKARI::GameProjectCameraViewSnapshot snapshot{};
    HIKARI::GameProjectWorldToScreenResult result{};
    if (!world.GetCamera().TryGetViewSnapshot(snapshot) ||
        !HIKARI::ProjectWorldToScreen(snapshot, point, HIKARI::GameProjectScreenCoordinateSpace::PhysicalOutputPixels,
                                      result))
        return false;
    const uint32_t inFront = HIKARI::GameProjectWorldToScreenFlags(HIKARI::GameProjectWorldToScreenFlag::InFront);
    const auto& rect = snapshot.sceneContentPhysical;
    const float width = rect.right - rect.left;
    const float height = rect.bottom - rect.top;
    if ((result.flags & inFront) == 0u || width <= 0.0f || height <= 0.0f)
        return false;
    u = std::clamp((result.x - rect.left) / width, kUvMinimum, kUvMaximum);
    v = std::clamp((result.y - rect.top) / height, kUvMinimum, kUvMaximum);
    return true;
}

void StartPulse(GourdAwakenFxState& fx, float scale) {
    fx.pulseAge = 0.0f;
    fx.pulseScale = scale;
    fx.heat = 1.0f;
}

// 見ていない間に増えた数は、見たことにする（後からまとめて一拍を出さない）。
void Reset(GourdShot& shot) {
    GourdAwakenFxState& fx = shot.awakenFx;
    fx.shotsSeen = shot.shotsFired;
    fx.igniteSeen = shot.awakenIgniteSerial;
    fx.impactSeen = shot.awakenImpactSerial;
    fx.pulseAge = -1.0f;
    fx.impactAge = -1.0f;
    fx.heat = 0.0f;
    fx.pull = 0.0f;
    fx.gatherClock = 0.0f;
    fx.aura = 0.0f;
    fx.fire = 0.0f;
    fx.hush = 0.0f;
}

// 当たった所の 1 m が、画面の高さを 1 としていくつに写るか。
float ScreenPerMeter(HIKARI::WorldView& world, HIKARI::GameProjectFloat3 at) {
    HIKARI::GameProjectCameraPose pose{};
    if (!world.GetCamera().GetRenderedPose(pose))
        return 0.0f;
    const float distance = std::max(VectorMath::Length(VectorMath::Difference(at, pose.eye)), 1.0f);
    const float fov = pose.verticalFovRadians > 0.01f ? pose.verticalFovRadians : kFallbackFov;
    return 1.0f / (2.0f * distance * std::tan(fov * 0.5f));
}

} // namespace

void Update(HIKARI::WorldView& world, HIKARI::ObjectView object, const Gourd& gourd, GourdShot& shot,
            const HIKARI::FrameContext& frame) {
    GourdAwakenFxState& fx = shot.awakenFx;
    const float show = shot.showPull;
    shot.showPull = 0.0f;
    const float hush = shot.showHush;
    shot.showHush = 0.0f;
    const bool awakened = GourdShotRules::IsAwakened(shot);
    if (!shot.awakenFxProfile.IsSet() ||
        (!awakened && show <= 0.0f && fx.pulseAge < 0.0f && fx.impactAge < 0.0f && fx.pull <= kFloor &&
         fx.heat <= 0.0f && fx.aura <= kFloor && hush <= 0.0f && fx.hush <= kFloor)) {
        Reset(shot);
        return;
    }
    // ひょうたんの模型に分類を付ける（実行時の指定は、世界を作り直すと消えるので、効果を出す間は毎フレーム入れる）。
    (void)object.GetModel().SetPostGroupMask(kGourdPostGroup);
    // 実時間で進める（命中の止めの間も、輪は動き続ける）。
    const float dt = std::max(0.0f, frame.unscaledDt);
    if (fx.shotsSeen != shot.shotsFired) {
        fx.shotsSeen = shot.shotsFired;
        if (shot.lastShotAwakened && shot.awakenFxFirePulse > 0.0f)
            StartPulse(fx, shot.awakenFxFirePulse);
    }
    if (fx.igniteSeen != shot.awakenIgniteSerial) {
        fx.igniteSeen = shot.awakenIgniteSerial;
        StartPulse(fx, std::max(shot.awakenFxFirePulse, 0.0f) * kIgniteScale);
    }
    if (fx.impactSeen != shot.awakenImpactSerial) {
        fx.impactSeen = shot.awakenImpactSerial;
        fx.impactAge = 0.0f;
    }

    // 火を吸った後（火弾の状態）と、火を吸った弾を撃った一拍・その命中の間は、色を炎の色へ寄せ、全部を強める。
    const bool flame = (awakened && GourdRules::IsFireShot(gourd)) ||
                       (shot.lastShotAwakened && shot.lastShotFire && (fx.pulseAge >= 0.0f || fx.impactAge >= 0.0f));
    fx.fire += std::clamp((flame ? 1.0f : 0.0f) - fx.fire, -kFireFall * dt, kFireRise * dt);
    const float boost = 1.0f + (std::max(shot.awakenFireFxScale, 1.0f) - 1.0f) * fx.fire;

    // 寄り：溜めの進みと、演出が頼んだ強さ。
    const bool charging = awakened && GourdShotRules::IsWindingUp(shot);
    const float frames = static_cast<float>(std::max(1, GourdShotRules::GetWindupFrames(shot)));
    const float progress =
        charging ? VectorMath::Clamp01(static_cast<float>(shot.processedTick - shot.beginTick) / frames) : 0.0f;
    const float wanted = std::max(charging ? shot.awakenFxChargePull * VectorMath::Smoothstep(progress) : 0.0f, show);
    fx.pull += std::clamp(wanted - fx.pull, -kPullFall * dt, kPullRise * dt);
    fx.hush += std::clamp(VectorMath::Clamp01(hush) - fx.hush, -kHushFall * dt, kHushRise * dt);

    // 口の輪：寄っている間は、外から口へすぼまる輪を繰り返す。一拍の間は、口から広がる輪（こちらを先に見る）。
    float ringRadius = 0.0f;
    float ringStrength = 0.0f;
    float flash = 0.0f;
    float flow = 0.0f;
    if (fx.pull > 0.05f && shot.awakenFxGatherRing > 0.0f) {
        const float period = std::max(shot.awakenFxGatherRingSeconds, 0.05f);
        const float t = std::fmod(fx.gatherClock, period) / period;
        ringRadius = kGatherStartRadius * (1.0f - t * t);
        // 輪のずらしは、幅に対して大きすぎると画を筋に引き伸ばす：寄りが強くても、輪の強さは 1 倍まで。
        ringStrength = -shot.awakenFxGatherRing * std::min(fx.pull, 1.0f) * VectorMath::Smoothstep(t / kGatherFadeInShare);
        fx.gatherClock += dt;
    } else {
        fx.gatherClock = 0.0f;
    }
    if (fx.pulseAge >= 0.0f) {
        const float t = fx.pulseAge / std::max(shot.awakenFxPulseSeconds, 0.05f);
        if (t >= 1.0f) {
            fx.pulseAge = -1.0f;
        } else {
            // 速く広がって、ゆっくり止まる。強さは引いて行く。
            const float left = 1.0f - t;
            const float early = std::max(1.0f - t / kFlashShare, 0.0f);
            ringRadius = shot.awakenFxPulseRadius * (1.0f - left * left);
            ringStrength = fx.pulseScale * left * std::sqrt(left);
            flash = shot.awakenFxFlash * fx.pulseScale * early * early;
            flow = VectorMath::Clamp01(shot.awakenFxFlow * fx.pulseScale * left * left);
            fx.pulseAge += dt;
        }
    }

    // 溜めの間と、演出が吸い込ませている間は、口のまわりが少しずつ明るむ。
    flash = std::max(flash, shot.awakenFxChargeGlow * std::max(progress * progress, std::min(show, 1.0f) * 0.6f));
    // 陽炎：目覚めている間ずっと。溜めと、撃った後に強まる。
    fx.heat = std::max(0.0f, fx.heat - dt / kHeatSeconds);
    float haze = (awakened ? std::max(shot.awakenFxHaze, 0.0f) : 0.0f) + shot.awakenFxChargeHaze * progress +
                 kHeatHaze * fx.heat * fx.heat + kShowHazeShare * show;

    // 内の光：目覚めている間ずっと灯り、溜めで強まり、撃った瞬間・目覚めた瞬間にいちばん強い。演出が吸い込ませている間は、
    // 目覚める前から、吸い込みに合わせて灯り始める。
    const float pulseLeft =
        fx.pulseAge >= 0.0f ? 1.0f - VectorMath::Clamp01(fx.pulseAge / std::max(shot.awakenFxPulseSeconds, 0.05f)) : 0.0f;
    const float auraWanted = (awakened ? std::max(shot.awakenFxAura, 0.0f) : 0.0f) +
                             shot.awakenFxAuraCharge * progress * progress + shot.awakenFxAuraShow * show +
                             shot.awakenFxAuraPulse * fx.pulseScale * pulseLeft;
    fx.aura += std::clamp(auraWanted - fx.aura, -kAuraFall * dt, kAuraRise * dt);
    float aura = fx.aura;
    float gourdRadius = 0.0f;
    if (aura > kFloor && Project(world, gourd.drawPosition, fx.gourdU, fx.gourdV))
        gourdRadius = std::max(gourd.height, gourd.radius * 2.0f) * kGourdRadiusShare * ScreenPerMeter(world, gourd.drawPosition);
    if (gourdRadius <= 0.0f)
        aura = 0.0f;

    // 命中の輪：当たった所から、決めた長さ (m) まで広がる（画面の上の大きさは、距離と画角で決まる）。
    float hitRadius = 0.0f;
    float hitStrength = 0.0f;
    float punch = 0.0f;
    float hitFlash = 0.0f;
    float hitFrame = 0.0f;
    float hitFlow = 0.0f;
    float hitChroma = 0.0f;
    float hitZoom = 0.0f;
    if (fx.impactAge >= 0.0f) {
        // 閃き：当たった瞬間がいちばん明るく、すぐ引く。頭への命中は強く、胴への命中は弱く。
        const float flashLeft =
            1.0f - VectorMath::Clamp01(fx.impactAge / std::max(shot.awakenFxHitFlashSeconds, 0.02f));
        const float flashPeak = shot.awakenImpactHead ? shot.awakenFxHitFlashHead : shot.awakenFxHitFlash;
        // 押し：当たった瞬間がいちばん強く、すぐ戻る。
        const float punchLeft = 1.0f - VectorMath::Clamp01(fx.impactAge / std::max(shot.awakenFxHitPunchSeconds, 0.02f));
        const float t = VectorMath::Clamp01(fx.impactAge / std::max(shot.awakenFxImpactSeconds, 0.05f));
        // 弾け・寄り・色ずれ：当たった瞬間がいちばん強く、始めに速く引く。一枚：決めた F の間だけ（実時間。止めの間に見せる）。
        const float share = shot.awakenImpactHead ? 1.0f : VectorMath::Clamp01(shot.awakenFxHitBodyShare);
        const float feelLeft = 1.0f - VectorMath::Clamp01(fx.impactAge / std::max(shot.awakenFxHitSeconds, 0.05f));
        const float frameSeconds = FixedTick::Seconds(shot.awakenFxHitFrameFrames);
        if (t >= 1.0f && feelLeft <= 0.0f) {
            fx.impactAge = -1.0f;
        } else {
            const float left = 1.0f - t;
            if (Project(world, shot.awakenImpactAt, fx.hitU, fx.hitV)) {
                // 一枚は、頭への命中だけ（胴にも出すと、撃つたびに画が途切れて見えにくい）。
                if (shot.awakenImpactHead)
                    hitFrame = VectorMath::Clamp01(shot.awakenFxHitFrame) *
                               (1.0f - VectorMath::Clamp01((fx.impactAge - frameSeconds) / kHitFrameFade));
                hitFlow = VectorMath::Clamp01(shot.awakenFxHitFlow) * share * feelLeft * feelLeft;
                hitChroma = std::max(shot.awakenFxHitChroma, 0.0f) * share * feelLeft * feelLeft;
                hitZoom = std::max(shot.awakenFxHitZoom, 0.0f) * share * feelLeft * feelLeft * feelLeft;
                hitRadius = shot.awakenFxImpactMeters * ScreenPerMeter(world, shot.awakenImpactAt) * (1.0f - left * left);
                hitStrength = shot.awakenFxImpactRing * left * std::sqrt(left);
                punch = VectorMath::Clamp01(shot.awakenFxHitPunch) * punchLeft * punchLeft;
                hitFlash = std::max(flashPeak, 0.0f) * flashLeft * flashLeft;
            }
            fx.impactAge += dt;
        }
    }

    // 口がカメラの後ろにある・写せない間は、口のまわりの効果を出さない（決め打ちの所へ寄せない）。
    if (!Project(world, gourd.drawMouthPosition, fx.mouthU, fx.mouthV)) {
        ringStrength = 0.0f;
        flash = 0.0f;
        flow = 0.0f;
        haze = 0.0f;
        fx.pull = 0.0f;
    }
    // 火を吸った後の倍率（屈折の輪には掛けない：ずらしが大きいと、画が筋に引き伸ばされる）。
    aura *= boost;
    haze *= boost;
    flash *= boost;
    hitFlash *= boost;
    punch = VectorMath::Clamp01(punch * boost);
    const bool active = fx.pull > kFloor || std::fabs(ringStrength) > kFloor || flash > kFloor || flow > kFloor ||
                        hitStrength > kFloor || punch > kFloor || hitFlash > kFloor || hitFrame > kFloor ||
                        hitFlow > kFloor || hitZoom > kFloor || fx.hush > kFloor;
    if (!active && haze <= kFloor && aura <= kFloor)
        return;
    HIKARI::GameProjectActionPostFrameRequest request{};
    request.sourceId = kSource ^ object.GetHandle().value;
    request.priority = active ? kActivePriority : kIdlePriority;
    request.values[kMouthSlot] = {fx.pull, haze, fx.mouthU, fx.mouthV};
    request.channelMasks[kMouthSlot] = kAllChannels;
    request.values[kPulseSlot] = {ringRadius, ringStrength, flash, flow};
    request.channelMasks[kPulseSlot] = kAllChannels;
    request.values[kHitSlot] = {fx.hitU, fx.hitV, hitRadius, hitStrength};
    request.channelMasks[kHitSlot] = kAllChannels;
    request.values[kAuraSlot] = {aura, fx.gourdU, fx.gourdV, gourdRadius};
    request.channelMasks[kAuraSlot] = kAllChannels;
    request.values[kHitFeelSlot] = {hitFrame, hitFlow, hitChroma, hitZoom};
    request.channelMasks[kHitFeelSlot] = kAllChannels;
    request.values[kHushSlot] = {fx.hush, 0.0f, 0.0f, 0.0f};
    request.channelMasks[kHushSlot] = 1u;
    request.values[kPunchSlot] = {punch, 0.0f, 0.0f, hitFlash};
    request.channelMasks[kPunchSlot] = kPunchChannels;
    const auto auraColor = VectorMath::Lerp(ToGP(shot.awakenFxAuraColor), ToGP(shot.awakenFireAuraColor), fx.fire);
    const auto flashColor = VectorMath::Lerp(ToGP(shot.awakenFxFlashColor), ToGP(shot.awakenFireFlashColor), fx.fire);
    request.values[kAuraColorSlot] = {auraColor.x, auraColor.y, auraColor.z, 0.0f};
    request.channelMasks[kAuraColorSlot] = kColorChannels;
    request.values[kFlashColorSlot] = {flashColor.x, flashColor.y, flashColor.z, 0.0f};
    request.channelMasks[kFlashColorSlot] = kColorChannels;
    (void)world.GetPresentationVfx().SubmitActionPostProfile(std::string_view(shot.awakenFxProfile.guid), request);
}

} // namespace Project_TD2_2::GourdAwakenFx
