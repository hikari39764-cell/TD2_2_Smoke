#include "BossAnimRecovery.h"

#include <algorithm>
#include <string>

#include "HIKARI/Project/ActionViews.h"
#include "BossAnimBody.h"
#include "../Boss/BossComponent.h"
#include "../Boss/BossMath.h"
#include "../Common/GameLog.h"

namespace Project_TD2_2 {

namespace {

// 技を流し切ったとみなす、クリップの終わりまでの残り F。描画は tick の間を補間するので、最後に見えた姿は
// 終わりの 1 F ほど手前になる。
constexpr float kEndSlackFrames = 2.0f;
// 層が全身を覆ったとみなす重み。
constexpr float kCoveredWeight = 0.999f;
// 収めのクリップの状態を読めないまま、この秒を過ぎたら待機へ戻す（流れていないクリップで止まらない）。
constexpr float kUnreadableSeconds = 0.25f;

bool ReachedEnd(const BossAnimBodyState& state) {
    if (state.layerFrames <= 0)
        return false;
    const float frames = static_cast<float>(state.layerFrames);
    return state.layerNormalized * frames >= frames - kEndSlackFrames;
}

bool Missing(const BossAnimBodyState& state, const std::string& clip) {
    return std::find(state.recoverMissing.begin(), state.recoverMissing.end(), clip) != state.recoverMissing.end();
}

// 収めのクリップを下の層で 1 度だけ流す。模型に無いクリップは覚えて、次から試さない（技ごとに収めがあるとは
// 限らない）。
bool PlayRecover(const HIKARI::AnimationView& animation, uint64_t handle, const Boss& settings,
                 BossAnimBodyState& state, const std::string& moveClip) {
    if (settings.animBodyRecoverSuffix.empty() || settings.animBodyIdleClip.empty())
        return false;
    const std::string clip = moveClip + settings.animBodyRecoverSuffix;
    if (Missing(state, clip))
        return false;
    if (!animation.Play(handle, clip, 0u, 1u)) {
        state.recoverMissing.push_back(clip);
        GameLog::InfoBounded<200>("Boss", "[AnimBody] RecoverClip %s missing（なめらかに下ろして待機へ）",
                                  clip.c_str());
        return false;
    }
    state.playing = clip;
    state.recoverClip = clip;
    state.recoverElapsed = 0.0f;
    GameLog::InfoBounded<200>("Boss", "[AnimBody] RecoverClip %s", clip.c_str());
    return true;
}

void BackToIdle(const HIKARI::AnimationView& animation, uint64_t handle, const Boss& settings, BossAnimBodyState& state,
                float blendSeconds) {
    state.recoverClip.clear();
    const bool started = blendSeconds > 0.0f
                             ? animation.CrossFade(handle, settings.animBodyIdleClip, blendSeconds, 1u, 1u)
                             : animation.Play(handle, settings.animBodyIdleClip, 1u, 1u);
    // 流せなければ、次のフレームに BossAnimBody の待機の流し直しが拾う。
    state.playing = started ? settings.animBodyIdleClip : std::string{};
}

} // namespace

void BossAnimRecovery::Begin(const HIKARI::AnimationView& animation, uint64_t handle, const Boss& settings,
                             BossAnimBodyState& state) {
    const std::string clip = state.layerClip;
    state.layerClip.clear();
    state.releaseClip.clear();
    if (ReachedEnd(state) && PlayRecover(animation, handle, settings, state, clip)) {
        // 収めの 0 帧は技の最後の帧と同じ姿なので、混ぜずに外す（混ぜると 2 つの同じ姿を混ぜるだけで、下の層が
        // 1 フレーム遅れて切り替わった時に待機の姿が透ける）。
        (void)animation.ClearMaskedPoseLayer(handle, 0.0f);
        return;
    }
    if (settings.animBodyReturnSeconds <= 0.0f || state.layerWeight <= 0.0f) {
        (void)animation.ClearMaskedPoseLayer(handle, 0.0f);
        return;
    }
    // エンジンの層の外し方は直線で、始めと終わりに角が出る。重みを自分で毎フレーム置いて、なめらかな曲線で下ろす。
    state.releaseClip = clip;
    state.releaseNormalized = state.layerNormalized;
    state.releaseStartWeight = state.layerWeight;
    state.releaseSeconds = settings.animBodyReturnSeconds;
    state.releaseElapsed = 0.0f;
}

void BossAnimRecovery::StepRelease(const HIKARI::AnimationView& animation, uint64_t handle, std::string_view maskRoot,
                                   BossAnimBodyState& state, float seconds) {
    if (state.releaseClip.empty())
        return;
    state.releaseElapsed += std::max(0.0f, seconds);
    const float u = state.releaseElapsed / std::max(1.0e-3f, state.releaseSeconds);
    if (u >= 1.0f) {
        (void)animation.ClearMaskedPoseLayer(handle, 0.0f);
        state.releaseClip.clear();
        return;
    }
    const float weight = state.releaseStartWeight * (1.0f - BossMath::Smooth(u));
    if (!animation.SetMaskedPoseLayer(handle, state.releaseClip, maskRoot, state.releaseNormalized, weight, 0.0f)) {
        (void)animation.ClearMaskedPoseLayer(handle, 0.0f);
        state.releaseClip.clear();
    }
}

void BossAnimRecovery::StepBase(const HIKARI::AnimationView& animation, uint64_t handle, const Boss& settings,
                                BossAnimBodyState& state, float seconds) {
    if (state.recoverClip.empty())
        return;
    if (state.layerWeight >= kCoveredWeight) {
        BackToIdle(animation, handle, settings, state, 0.0f);
        return;
    }
    // 収めの終わりで混ぜ終わるよう、残りが混ぜる長さになった所から待機へ混ぜ始める（流し終えた後の止まった姿を
    // 見せない）。
    // 流し始めたフレームは、まだ状態を読めないことがある。読めないまま続く時だけ待機へ戻す。
    state.recoverElapsed += std::max(0.0f, seconds);
    const float blend = std::max(0.0f, settings.animBodyRecoverIdleSeconds);
    HIKARI::GameProjectAnimationState now{};
    const bool read = animation.GetState(handle, now) && now.valid != 0u;
    const bool ending = read && (now.finished != 0u || now.timeSeconds >= now.durationSeconds - blend);
    if (ending || (!read && state.recoverElapsed > kUnreadableSeconds))
        BackToIdle(animation, handle, settings, state, blend);
}

void BossAnimRecovery::CancelRelease(BossAnimBodyState& state) { state.releaseClip.clear(); }

void BossAnimRecovery::Hasten(BossAnimBodyState& state, float seconds) {
    if (state.releaseClip.empty())
        return;
    // 下ろす長さだけを替えると重みが跳ぶので、いまの重みを始めの重みにして下ろし直す。
    const float u = std::min(1.0f, state.releaseElapsed / std::max(1.0e-3f, state.releaseSeconds));
    state.releaseStartWeight *= 1.0f - BossMath::Smooth(u);
    state.releaseElapsed = 0.0f;
    state.releaseSeconds = std::min(state.releaseSeconds, std::max(0.0f, seconds));
}

void BossAnimRecovery::Reset(BossAnimBodyState& state) {
    state.releaseClip.clear();
    state.recoverClip.clear();
}

} // namespace Project_TD2_2
