#include "ShowSkip.h"

#include <algorithm>

#include "../Common/GameLog.h"
#include "../Common/GameSession.h"
#include "../Ui/SpriteFont.h"
#include "../Ui/SpriteText.h"

namespace Project_TD2_2 {
namespace {

// 札の後ろに敷く、縁のぼけた影の大きさ（文と条の幅・高さに対する倍率）と濃さ。
constexpr float kBackWidthScale = 1.5f;
constexpr float kBackHeightScale = 2.2f;
constexpr HIKARI::Color kBackColor{0.0f, 0.0f, 0.0f, 0.45f};
constexpr HIKARI::Color kShadowColor{0.0f, 0.0f, 0.0f, 0.55f};

const char* ShowName(SkipShow show) {
    switch (show) {
    case SkipShow::Opening: return "Opening";
    case SkipShow::Intro: return "Intro";
    case SkipShow::Shift: return "Shift";
    case SkipShow::Final: return "Final";
    case SkipShow::FinalRoar: return "FinalRoar";
    case SkipShow::Ending: return "Ending";
    }
    return "?";
}

HIKARI::Color Faded(HIKARI::Color color, float alpha) {
    color.a *= alpha;
    return color;
}

float MoveToward(float value, float target, float step) {
    if (value < target)
        return std::min(target, value + step);
    return std::max(target, value - step);
}

// 新しく飛ばせる間に入った：前の長押しを忘れ、いま押している入力は一度離すまで数えない。
void Restart(ShowSkip& skip, SkipShow show) {
    skip.askedShow = show;
    skip.armed = false;
    skip.held = 0.0f;
    skip.done = false;
    skip.touched = false;
    skip.sinceHeld = 1000.0f;
}

bool Step(HIKARI::WorldView& world, ShowSkip& skip, const HIKARI::FrameContext& frame, SkipShow show) {
    // 同じフレームに 2 度は数えない。
    if (skip.asked && skip.askedFrame == frame.frameIndex)
        return false;
    // 前のフレームに頼まれていない・演出が替わった：新しく飛ばせる間。入りを飛ばして、残り（咆哮と目覚め）へ移った時に
    // まだ押していれば、離さなくても次の分を数え始める。
    if (!skip.asked || frame.frameIndex > skip.askedFrame + 1 || skip.askedShow != show) {
        const bool carried = skip.done && skip.askedShow == SkipShow::Final && show == SkipShow::FinalRoar;
        Restart(skip, show);
        skip.armed = carried;
        skip.touched = carried;
    }
    skip.asked = true;
    skip.askedFrame = frame.frameIndex;
    skip.askedSinceDraw = true;

    const HIKARI::GameProjectInputActionState action = GameSession::ReadAction(world.GetInput(), kShowSkipAction);
    const float dt = std::max(0.0f, frame.unscaledDt);
    const float hold = std::max(0.05f, skip.holdSeconds);
    if (action.down == 0u)
        skip.armed = true;
    const bool holding = skip.armed && action.down != 0u && !skip.done;
    if (holding) {
        skip.held = std::min(hold, skip.held + dt);
        skip.touched = true;
        skip.sinceHeld = 0.0f;
    } else {
        skip.sinceHeld = std::min(1000.0f, skip.sinceHeld + dt);
        if (!skip.done)
            skip.held = std::max(0.0f, skip.held - dt * hold / std::max(0.01f, skip.drainSeconds));
    }
    if (!holding || skip.held < hold)
        return false;
    skip.done = true;
    skip.swallowing = true;
    GameLog::InfoBounded<96>("Show", "SkipHeld show=%s frame=%llu hold=%.2f", ShowName(show),
                             static_cast<unsigned long long>(frame.frameIndex), static_cast<double>(hold));
    return true;
}

void Draw(SpriteFont& font, const ShowSkip& skip) {
    const float alpha = skip.alpha;
    SpriteText::CapStyle key{};
    key.boxed = false;
    key.textShare = 1.0f;
    key.gapShare = 0.0f;
    const float width = SpriteText::MeasureRich(font, skip.label, ShowSkip::textSize, key);
    if (!(width > 0.0f))
        return;
    const float left = skip.right - width;
    const float barTop = skip.bottom - ShowSkip::barHeight;
    const float textTop = barTop - ShowSkip::barGap - ShowSkip::textSize;
    // 後ろの影：文と条をまとめた矩形の真ん中に。
    const float blockHeight = skip.bottom - textTop;
    const float backWidth = width * kBackWidthScale;
    const float backHeight = blockHeight * kBackHeightScale;
    SpriteText::Soft(font, left + 0.5f * (width - backWidth), textTop + 0.5f * (blockHeight - backHeight), backWidth,
                     backHeight, Faded(kBackColor, alpha));
    key.text = Faded(kShadowColor, alpha);
    SpriteText::DrawRich(font, skip.label, left + ShowSkip::shadowOffset, textTop + ShowSkip::shadowOffset,
                         ShowSkip::textSize, Faded(kShadowColor, alpha), key);
    key.text = Faded(skip.keyColor, alpha);
    SpriteText::DrawRich(font, skip.label, left, textTop, ShowSkip::textSize, Faded(skip.textColor, alpha), key);
    // 条：文の幅いっぱいの空の所と、押し続けた分だけ左から満ちる所。
    const float fill = std::clamp(skip.held / std::max(0.05f, skip.holdSeconds), 0.0f, 1.0f);
    SpriteText::Box(font, left, barTop, width, ShowSkip::barHeight, Faded(skip.barBackColor, alpha));
    if (fill > 0.0f)
        SpriteText::Box(font, left, barTop, width * fill, ShowSkip::barHeight, Faded(skip.barFillColor, alpha));
}

} // namespace

bool ShowSkipRules::Ask(HIKARI::WorldView& world, const HIKARI::FrameContext& frame, SkipShow show) {
    bool found = false;
    bool skip = false;
    HIKARI::ForEach<ShowSkip>([&](HIKARI::Entity, ShowSkip& component) {
        if (found)
            return;
        found = true;
        skip = Step(world, component, frame, show);
    });
    return skip;
}

bool ShowSkipRules::Swallowing() {
    bool swallowing = false;
    HIKARI::ForEach<ShowSkip>([&](HIKARI::Entity, ShowSkip& skip) { swallowing = swallowing || skip.swallowing; });
    return swallowing;
}

void ShowSkipSystem::LateUpdate() {
    const float real = std::max(0.0f, HIKARI::Time::Unscaled());
    const bool keyDown = HIKARI::Input::Down(kShowSkipAction);
    HIKARI::ForEach<ShowSkip>([&](HIKARI::Entity entity, ShowSkip& skip) {
        if (skip.swallowing && !keyDown)
            skip.swallowing = false;
        const bool asked = skip.askedSinceDraw;
        skip.askedSinceDraw = false;
        // 出す間：飛ばせる演出の間に押した後、押している間と離して lingerSeconds の間（飛ばしたら、満ちた条のまま消す）。
        const bool wanted = asked && skip.touched && !skip.done && skip.sinceHeld <= skip.lingerSeconds;
        const float seconds = wanted ? ShowSkip::fadeInSeconds : ShowSkip::fadeOutSeconds;
        skip.alpha = MoveToward(skip.alpha, wanted ? 1.0f : 0.0f, seconds > 0.0f ? real / seconds : 1.0f);
        if (!(skip.alpha > 0.002f))
            return;
        SpriteFont* font = entity.Get<SpriteFont>();
        if (font != nullptr)
            Draw(*font, skip);
    });
}

} // namespace Project_TD2_2
