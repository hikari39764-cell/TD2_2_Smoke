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
constexpr std::string_view kChasePrefix = "Chase:";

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
const FinalLensClip* ClipAt(const FinalLensClips& clips, float seconds, FinalLensClipKind kind) {
    const FinalLensClip* best = nullptr;
    for (size_t index = 0; index < clips.count; ++index) {
        const FinalLensClip& clip = clips.items[index];
        if (clip.kind != kind || seconds < clip.start || seconds > clip.start + clip.length)
            continue;
        if (best == nullptr || clip.start >= best->start)
            best = &clip;
    }
    return best;
}

void SubmitBars(HIKARI::WorldView& world, const FinalLensSettings& settings, float amount) {
    HIKARI::GameProjectUiSpriteRequest request{};
    // 帯 1 本の高さ（参照の画面の画素）：画面の比より横長に見せる分だけ。
    const float full = 0.5f * (request.referenceHeight - request.referenceWidth / std::max(settings.barsAspect, 0.1f));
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

bool FinalPhaseLens::AddClip(FinalLensState& lens, std::string_view name, float start, float length) {
    const bool focus = name.starts_with(kFocusPrefix);
    const bool blur = name.starts_with(kBlurPrefix);
    const bool chase = name.starts_with(kChasePrefix);
    if (!focus && !blur && !chase)
        return false;
    if (lens.clips.count >= lens.clips.items.size())
        return true;
    FinalLensClip clip;
    clip.start = start;
    clip.length = std::max(length, 0.0f);
    clip.kind = focus ? FinalLensClipKind::Focus : blur ? FinalLensClipKind::Blur : FinalLensClipKind::Chase;
    if (focus) {
        float values[3] = {0.0f, -1.0f, 1.0f};
        ReadValues(name.substr(kFocusPrefix.size()), values, 3);
        clip.a0 = values[0];
        clip.a1 = values[1] > 0.0f ? values[1] : values[0];
        clip.b0 = values[2];
    } else if (blur) {
        float values[2] = {0.0f, 0.0f};
        ReadValues(name.substr(kBlurPrefix.size()), values, 2);
        clip.a0 = values[0];
        clip.b0 = values[1];
    } else {
        float values[1] = {1.0f};
        ReadValues(name.substr(kChasePrefix.size()), values, 1);
        clip.a0 = std::max(values[0], 0.0f);
    }
    lens.clips.items[lens.clips.count++] = clip;
    return true;
}

void FinalPhaseLens::Submit(HIKARI::WorldView& world, const FinalLensSettings& settings, FinalLensState& lens,
                            float seconds, bool showing, float unscaledSeconds) {
    // 上下の黒帯。
    lens.bars = Blend(lens.bars, showing && settings.barsAspect > 0.0f, unscaledSeconds, settings.barsFadeSeconds);
    if (lens.bars > 0.0f)
        SubmitBars(world, settings, lens.bars);

    // ピント：区間の中は、距離を始め → 終わりへなめらかに寄せる。
    const FinalLensClip* focus = showing ? ClipAt(lens.clips, seconds, FinalLensClipKind::Focus) : nullptr;
    const bool focused = focus != nullptr && focus->b0 > 0.0f && focus->a0 > 0.0f;
    lens.focusWeight = Blend(lens.focusWeight, focused, unscaledSeconds, settings.focusFadeSeconds);
    if (focused && lens.focusWeight > 0.0f) {
        const float t =
            VectorMath::Smoothstep(VectorMath::Clamp01((seconds - focus->start) / std::max(focus->length, 0.01f)));
        const float distance = VectorMath::Lerp(focus->a0, focus->a1, t);
        HIKARI::GameProjectCameraDepthOfFieldRequest request{};
        request.cameraObjectHandle = 0; // いま画を出しているカメラ
        request.sourceId = kFocusSource;
        request.priority = kPriority;
        request.weight = lens.focusWeight;
        request.settings.enabled = 1;
        request.settings.focusDistance = distance;
        request.settings.focusRange = distance * std::max(0.0f, settings.focusRangeShare);
        request.settings.nearTransition = std::max(0.05f, distance * settings.focusNearShare);
        request.settings.farTransition = std::max(0.05f, distance * settings.focusFarShare);
        request.settings.nearBlurRadius1080pPixels = std::clamp(settings.focusNearBlurPixels * focus->b0, 0.0f, 64.0f);
        request.settings.farBlurRadius1080pPixels = std::clamp(settings.focusFarBlurPixels * focus->b0, 0.0f, 64.0f);
        (void)world.GetCamera().SubmitDepthOfField(request);
    }

    // 追い撮りのぶれ：区間（Chase）の中はその強さ、外は 0。動きのぼかしと同じ長さで実時間で寄せる（溜めの後の強めも
    // なめらかに）。
    const FinalLensClip* chase = showing ? ClipAt(lens.clips, seconds, FinalLensClipKind::Chase) : nullptr;
    const float wantChase = chase != nullptr ? chase->a0 : 0.0f;
    const float chaseEase =
        settings.motionBlurBlendSeconds > 0.0f
            ? std::clamp(std::max(0.0f, unscaledSeconds) / settings.motionBlurBlendSeconds, 0.0f, 1.0f)
            : 1.0f;
    lens.chase = VectorMath::Lerp(lens.chase, wantChase, chaseEase);
    if (lens.chase < 1.0e-3f)
        lens.chase = 0.0f;

    // 動きのぼかし：区間（Blur）の中はその強さ、ほかは既定の値。実時間で寄せる。
    if (!showing || !(settings.motionBlurShutter > 0.0f) || !(settings.motionBlurMaxPixels > 0.0f)) {
        lens.shutter = -1.0f;
        lens.pixels = -1.0f;
        return;
    }
    const FinalLensClip* blur = ClipAt(lens.clips, seconds, FinalLensClipKind::Blur);
    const float wantShutter = blur != nullptr ? blur->a0 : settings.motionBlurShutter;
    const float wantPixels = blur != nullptr ? blur->b0 : settings.motionBlurMaxPixels;
    if (lens.shutter < 0.0f || !(settings.motionBlurBlendSeconds > 0.0f)) {
        lens.shutter = wantShutter;
        lens.pixels = wantPixels;
    } else {
        const float ease = std::clamp(std::max(0.0f, unscaledSeconds) / settings.motionBlurBlendSeconds, 0.0f, 1.0f);
        lens.shutter = VectorMath::Lerp(lens.shutter, wantShutter, ease);
        lens.pixels = VectorMath::Lerp(lens.pixels, wantPixels, ease);
    }
    (void)Feedback::SubmitMotionBlur(world, kBlurSource, kPriority, 1.0f, lens.shutter, lens.pixels);
}

FinalLensSettings FinalPhaseLens::SettingsOf(const FinalPhase& final) {
    FinalLensSettings settings;
    settings.barsAspect = final.finalBarsAspect;
    settings.barsFadeSeconds = final.finalBarsFadeSeconds;
    settings.focusNearBlurPixels = final.finalFocusNearBlurPixels;
    settings.focusFarBlurPixels = final.finalFocusFarBlurPixels;
    settings.focusRangeShare = final.finalFocusRangeShare;
    settings.focusNearShare = final.finalFocusNearShare;
    settings.focusFarShare = final.finalFocusFarShare;
    settings.focusFadeSeconds = final.finalFocusFadeSeconds;
    settings.motionBlurShutter = final.finalMotionBlurShutter;
    settings.motionBlurMaxPixels = final.finalMotionBlurMaxPixels;
    settings.motionBlurBlendSeconds = final.finalMotionBlurBlendSeconds;
    return settings;
}

} // namespace Project_TD2_2
