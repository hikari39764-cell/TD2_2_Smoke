#include "FinalPhaseLens.h"

#include <algorithm>
#include <charconv>
#include <cmath>

#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Project/CameraLensTypes.h"
#include "HIKARI/Project/UiView.h"
#include "../Common/UiLayout.h"
#include "../Common/VectorMath.h"
#include "../Player/Feedback.h"

namespace Project_TD2_2 {
namespace {

// 出し元の番号と優先度（登場の演出のレンズの効果と同じ高さ。崩しの手応えより下）。
constexpr uint64_t kBlurSource = 0x5444324B01ull;
constexpr uint64_t kFocusSource = 0x5444324B02ull;
constexpr uint64_t kBarTopId = 0x5444324B03ull;
constexpr uint64_t kBarBottomId = 0x5444324B04ull;
constexpr int kPriority = Feedback::kBreakPriority - 10;
// 黒帯の重ね順（HUD の条より上、勝ち負けの画面の色より下）。
constexpr int kBarOrder = 90;
constexpr std::string_view kFocusPrefix = "Focus:";
constexpr std::string_view kBlurPrefix = "Blur:";

// 「:」で区切った数を、前から順に読む（読めない所は、渡された値のまま）。
void ReadValues(std::string_view text, float* values, size_t count) {
    for (size_t index = 0; index < count && !text.empty(); ++index) {
        const size_t split = text.find(':');
        const std::string_view part = text.substr(0, split);
        (void)std::from_chars(part.data(), part.data() + part.size(), values[index]);
        if (split == std::string_view::npos)
            break;
        text = text.substr(split + 1);
    }
}

// 0〜1 の強さを、実時間で wanted（1 か 0）へ寄せる。
float Blend(float now, bool wanted, float unscaledSeconds, float fadeSeconds) {
    const float step = fadeSeconds > 0.0f ? std::max(0.0f, unscaledSeconds) / fadeSeconds : 1.0f;
    return wanted ? std::min(1.0f, now + step) : std::max(0.0f, now - step);
}

// seconds が入っている区間のうち、後から始まった物。
const FinalLensClip* ClipAt(const FinalLensClips& clips, float seconds, bool blur) {
    const FinalLensClip* best = nullptr;
    for (size_t index = 0; index < clips.count; ++index) {
        const FinalLensClip& clip = clips.items[index];
        if (clip.blur != blur || seconds < clip.start || seconds > clip.start + clip.length)
            continue;
        if (best == nullptr || clip.start >= best->start)
            best = &clip;
    }
    return best;
}

void SubmitBars(HIKARI::WorldView& world, const FinalPhase& final, float amount) {
    HIKARI::GameProjectUiSpriteRequest request{};
    // 帯 1 本の高さ（参照の画面の画素）：画面の比より横長に見せる分だけ。
    const float full =
        0.5f * (request.referenceHeight - request.referenceWidth / std::max(final.finalBarsAspect, 0.1f));
    const float height = full * VectorMath::Smoothstep(amount);
    if (!(height > 0.5f))
        return;
    request.order = kBarOrder;
    request.x = 0.0f;
    request.width = request.referenceWidth;
    request.height = height;
    request.tint = {0.0f, 0.0f, 0.0f, 1.0f};
    request.sourceId = kBarTopId;
    request.y = 0.0f;
    (void)world.GetUi().SubmitSprite(UiLayout::kSolidTexture, request);
    request.sourceId = kBarBottomId;
    request.y = request.referenceHeight - height;
    (void)world.GetUi().SubmitSprite(UiLayout::kSolidTexture, request);
}

} // namespace

bool FinalPhaseLens::AddClip(FinalPhaseState& state, std::string_view name, float start, float length) {
    const bool focus = name.starts_with(kFocusPrefix);
    const bool blur = name.starts_with(kBlurPrefix);
    if (!focus && !blur)
        return false;
    if (state.lens.count >= state.lens.items.size())
        return true;
    FinalLensClip clip;
    clip.start = start;
    clip.length = std::max(length, 0.0f);
    clip.blur = blur;
    if (focus) {
        float values[3] = {0.0f, -1.0f, 1.0f};
        ReadValues(name.substr(kFocusPrefix.size()), values, 3);
        clip.a0 = values[0];
        clip.a1 = values[1] > 0.0f ? values[1] : values[0];
        clip.b0 = values[2];
    } else {
        float values[2] = {0.0f, 0.0f};
        ReadValues(name.substr(kBlurPrefix.size()), values, 2);
        clip.a0 = values[0];
        clip.b0 = values[1];
    }
    state.lens.items[state.lens.count++] = clip;
    return true;
}

void FinalPhaseLens::Submit(HIKARI::WorldView& world, FinalPhase& final, float seconds, bool showing,
                            float unscaledSeconds) {
    FinalPhaseState& state = final.state;
    // 上下の黒帯。
    state.lensBars =
        Blend(state.lensBars, showing && final.finalBarsAspect > 0.0f, unscaledSeconds, final.finalBarsFadeSeconds);
    if (state.lensBars > 0.0f)
        SubmitBars(world, final, state.lensBars);

    // ピント：区間の中は、距離を始め → 終わりへなめらかに寄せる。
    const FinalLensClip* focus = showing ? ClipAt(state.lens, seconds, false) : nullptr;
    const bool focused = focus != nullptr && focus->b0 > 0.0f && focus->a0 > 0.0f;
    state.lensFocusWeight = Blend(state.lensFocusWeight, focused, unscaledSeconds, final.finalFocusFadeSeconds);
    if (focused && state.lensFocusWeight > 0.0f) {
        const float t =
            VectorMath::Smoothstep(VectorMath::Clamp01((seconds - focus->start) / std::max(focus->length, 0.01f)));
        const float distance = VectorMath::Lerp(focus->a0, focus->a1, t);
        HIKARI::GameProjectCameraDepthOfFieldRequest request{};
        request.cameraObjectHandle = 0; // いま画を出しているカメラ
        request.sourceId = kFocusSource;
        request.priority = kPriority;
        request.weight = state.lensFocusWeight;
        request.settings.enabled = 1;
        request.settings.focusDistance = distance;
        request.settings.focusRange = distance * std::max(0.0f, final.finalFocusRangeShare);
        request.settings.nearTransition = std::max(0.05f, distance * final.finalFocusNearShare);
        request.settings.farTransition = std::max(0.05f, distance * final.finalFocusFarShare);
        request.settings.nearBlurRadius1080pPixels =
            std::clamp(final.finalFocusNearBlurPixels * focus->b0, 0.0f, 64.0f);
        request.settings.farBlurRadius1080pPixels = std::clamp(final.finalFocusFarBlurPixels * focus->b0, 0.0f, 64.0f);
        (void)world.GetCamera().SubmitDepthOfField(request);
    }

    // 動きのぼかし：区間（Blur）の中はその強さ、ほかは既定の値。実時間で寄せる。
    if (!showing || !(final.finalMotionBlurShutter > 0.0f) || !(final.finalMotionBlurMaxPixels > 0.0f)) {
        state.lensShutter = -1.0f;
        state.lensPixels = -1.0f;
        return;
    }
    const FinalLensClip* blur = ClipAt(state.lens, seconds, true);
    const float wantShutter = blur != nullptr ? blur->a0 : final.finalMotionBlurShutter;
    const float wantPixels = blur != nullptr ? blur->b0 : final.finalMotionBlurMaxPixels;
    if (state.lensShutter < 0.0f || !(final.finalMotionBlurBlendSeconds > 0.0f)) {
        state.lensShutter = wantShutter;
        state.lensPixels = wantPixels;
    } else {
        const float ease = std::clamp(std::max(0.0f, unscaledSeconds) / final.finalMotionBlurBlendSeconds, 0.0f, 1.0f);
        state.lensShutter = VectorMath::Lerp(state.lensShutter, wantShutter, ease);
        state.lensPixels = VectorMath::Lerp(state.lensPixels, wantPixels, ease);
    }
    (void)Feedback::SubmitMotionBlur(world, kBlurSource, kPriority, 1.0f, state.lensShutter, state.lensPixels);
}

} // namespace Project_TD2_2
