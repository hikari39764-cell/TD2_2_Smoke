#pragma once

#include "HIKARI/Project/VfxView.h"
#include "HIKARI/Project/WorldView.h"
#include "BossComponent.h"
#include "../Common/VfxParameters.h"
#include "../Common/VfxPlayback.h"
#include "../Common/FieldValues.h"

// ボスの見た目（BossVisuals・体の BossBody*）が共通に使う、エフェクトを出す・送る・止める
// 小さな関数と、エフェクト資産の入力の名前。
namespace Project_TD2_2::BossVfx {

// 資産の入力（エフェクト側の契約）。
inline constexpr const char* kAmountInput = "input.amount";
inline constexpr const char* kColorInput = "input.color";
// 剣先の火の粉の光の大きさ（0 で出さない。ナイフの尾は出さない）。
inline constexpr const char* kEmberInput = "input.ember";
// 同じ光を青白で出す入力（霞の技の構え。火を残す技の間は ember の橙で出す）。
inline constexpr const char* kMistInput = "input.mist";
// 斬撃のエフェクトの入力：fly＝刃を出す量、impact＝当たって砕ける量。
inline constexpr const char* kFlyInput = "input.fly";
inline constexpr const char* kImpactInput = "input.impact";
// 光の層（刃口・炎・光・屈折）の大きさ。霧の源（fly）とは別に、数フレームかけて縮める。
inline constexpr const char* kGlowInput = "input.glow";
// 刃の芯の線と面に貼った層（Blade Core・Edge Hard・膜・刃口の線）の明るさ（Color。層の色の倍率につなぐので色の
// 入力。飛んで来る刃を正面から見る時に 0 へ下げる）。
inline constexpr const char* kFaceInput = "input.face";
// 吸い込みに捕まった刃の、域に残った霧を消す層を働かせる（Bool）。eat＝翼を消す箱（Wing Eat Upper・Lower。捕まって
// から、エフェクトが消えるまで）、clear＝域の全体を消す箱（Swallow Clear。入りきってから、エフェクトが消えるまで）。
inline constexpr const char* kEatInput = "input.eat";
inline constexpr const char* kClearInput = "input.clear";
// 炎の輪のシェーダーの層の明るさ（Color。輪が消える時に 0 へ下げる）。
inline constexpr const char* kFadeInput = "input.fade";

// 位置・一様な大きさ・向き（既定は回さない）の変換。
inline HIKARI::GameProjectTransform Placed(HIKARI::GameProjectFloat3 position, float scale,
                                           HIKARI::GameProjectQuaternion rotation = {}) {
    HIKARI::GameProjectTransform transform{};
    transform.position = position;
    transform.rotation = rotation;
    transform.scale = {scale, scale, scale};
    return transform;
}

// 出す。資産が空なら出さずに無効な再生を返す。
inline HIKARI::GameProjectVfxPlaybackHandle Start(HIKARI::WorldView& world,
                                                  const HIKARI::GameProjectVfxPlayRequest& play) {
    if (play.asset.IsEmpty())
        return {};
    return world.GetVfx().Play(play);
}

// 出して、エフェクト側の速度を与える（{} なら速度では動かさず、位置を毎フレーム送る）。
inline HIKARI::GameProjectVfxPlaybackHandle StartMoving(HIKARI::WorldView& world,
                                                        const HIKARI::GameProjectVfxPlayRequest& play,
                                                        HIKARI::GameProjectFloat3 velocity) {
    const auto handle = Start(world, play);
    if (handle.IsValid())
        (void)world.GetVfx().SetVelocity(handle, velocity);
    return handle;
}

// 出ているエフェクトへ、変換と入力を送る。
inline void Send(HIKARI::WorldView& world, HIKARI::GameProjectVfxPlaybackHandle handle,
                 const HIKARI::GameProjectTransform& transform,
                 const HIKARI::GameProjectVfxParameterOverrides& parameters) {
    HIKARI::GameProjectVfxUpdateRequest update{};
    update.updateTransform = 1u;
    update.updateParameters = 1u;
    update.transform = transform;
    update.parameters = parameters;
    (void)world.GetVfx().Update(handle, update);
}

// 出ていなければ出し、出ていれば送る（出し続けるエフェクト）。
inline void StartOrSend(HIKARI::WorldView& world, HIKARI::GameProjectVfxPlaybackHandle& handle,
                        const HIKARI::GameProjectVfxAssetReference& asset,
                        const HIKARI::GameProjectTransform& transform,
                        const HIKARI::GameProjectVfxParameterOverrides& parameters) {
    if (handle.IsValid() || !asset.IsEmpty())
        (void)VfxPlayback::PlayOrUpdate(world, handle, asset, transform, parameters);
    else
        handle = {};
}

inline void StopHandle(HIKARI::WorldView& world, HIKARI::GameProjectVfxPlaybackHandle& handle) {
    if (handle.IsValid())
        world.GetVfx().Stop(handle);
    handle = {};
}

// 斬撃のエフェクトの資産：火を残す一撃は炎の刃、残さない一撃は煙の刃（出た刃を見れば、地面が燃えるかどうかが分かる）。
inline HIKARI::GameProjectVfxAssetReference SlashAsset(const Boss& boss, bool fire) {
    return fire || !boss.slashSmokeEffect.IsSet() ? VfxPlayback::Reference(boss.slashEffect)
                                                  : VfxPlayback::Reference(boss.slashSmokeEffect);
}

inline HIKARI::GameProjectVfxParameterOverrides SlashParameters(const BossSlashEffect& effect) {
    HIKARI::GameProjectVfxParameterOverrides parameters{};
    VfxParameters::SetFloat(parameters, kFlyInput, effect.flying ? effect.fly : 0.0f);
    VfxParameters::SetFloat(parameters, kImpactInput, effect.impactSeconds > 0.0f ? 1.0f : 0.0f);
    VfxParameters::SetFloat(parameters, kGlowInput, effect.glow * (1.0f + effect.bite));
    VfxParameters::SetColorAlpha(parameters, kFaceInput, {effect.face, effect.face, effect.face}, effect.face);
    VfxParameters::SetBool(parameters, kEatInput, effect.captured);
    VfxParameters::SetBool(parameters, kClearInput, effect.captured && !effect.flying);
    return parameters;
}

// 斬撃のエフェクトを effect の位置・向き・大きさで出す。位置は毎フレーム送るので、エフェクト側の速度では動かさない。
inline void StartSlash(HIKARI::WorldView& world, BossSlashEffect& effect,
                       const HIKARI::GameProjectVfxAssetReference& asset, uint32_t randomSeed) {
    HIKARI::GameProjectVfxPlayRequest play{};
    play.asset = asset;
    play.transform = Placed(effect.position, effect.scale, effect.rotation);
    play.randomSeed = randomSeed;
    play.parameters = SlashParameters(effect);
    effect.handle = StartMoving(world, play, {});
}

// 資産の向き：+X が飛ぶ向き、+Y が幅、+Z が厚み。pinch は、幅のほかの向きだけを細くする（引き込まれる刃が細い
// 筋になる）。
inline void SendSlash(HIKARI::WorldView& world, const BossSlashEffect& effect) {
    HIKARI::GameProjectTransform transform = Placed(effect.position, effect.scale, effect.rotation);
    transform.scale = {effect.scale * effect.pinch, effect.scale, effect.scale * effect.pinch};
    Send(world, effect.handle, transform, SlashParameters(effect));
}

// 斬撃の刃を砕けさせる：刃を出すのをやめ、衝撃の入力を slashImpactSeconds 出し、fadeSeconds で消し、勢いを
// slashHitSpeedScale 倍に落とす（その場で散る）。
inline void Shatter(const Boss& boss, BossSlashEffect& effect, float fadeSeconds) {
    effect.flying = false;
    effect.impactSeconds = boss.slashImpactSeconds;
    effect.fadeSeconds = fadeSeconds;
    const float scale = boss.slashHitSpeedScale;
    effect.velocity = {effect.velocity.x * scale, effect.velocity.y * scale, effect.velocity.z * scale};
}

// 炎の輪のエフェクトの入力：広がっている間は燃料を出し（flying）、シェーダーの層を glow の明るさにする。
inline HIKARI::GameProjectVfxParameterOverrides RingParameters(bool flying, float glow) {
    HIKARI::GameProjectVfxParameterOverrides parameters{};
    VfxParameters::SetFloat(parameters, kFlyInput, flying ? 1.0f : 0.0f);
    VfxParameters::SetColor(parameters, kFadeInput, {glow, glow, glow});
    return parameters;
}

} // namespace Project_TD2_2::BossVfx
