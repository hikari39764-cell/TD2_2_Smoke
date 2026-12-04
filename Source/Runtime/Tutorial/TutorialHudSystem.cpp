#include "TutorialHudSystem.h"

#include <algorithm>
#include <cstdio>
#include <string>

#include "HIKARI/Extend/World.h"
#include "../Common/ComponentLookup.h"
#include "../Common/GameSession.h"
#include "../Ui/SpriteFont.h"
#include "../Ui/SpriteText.h"
#include "TutorialFlow.h"
#include "TutorialFlowRules.h"
#include "TutorialHud.h"

namespace Project_TD2_2 {
namespace {

using namespace TutorialFlowRules;

constexpr int kMaxLines = 2;

HIKARI::Color Faded(HIKARI::Color color, float alpha) {
    color.a *= alpha;
    return color;
}

float Ramp(float time, float seconds) { return seconds > 0.0f ? std::clamp(time / seconds, 0.0f, 1.0f) : 1.0f; }

const std::string& GoalText(const TutorialHud& hud, int step, int goal) {
    switch (step) {
    case kStepWalk: return goal == 0 ? hud.walkGoal : hud.lookGoal;
    case kStepLock: return hud.lockGoal;
    case kStepShoot: return hud.shotGoal;
    case kStepAbsorb: return hud.absorbGoal;
    case kStepDodge: return hud.dodgeGoal;
    case kStepSwallow: return hud.swallowGoal;
    default: return hud.healGoal;
    }
}

// 数の目標は「 1/3」を足す（[ ] で囲み、ボタンの名前と同じ控えめな色にする）。
std::string LineText(const TutorialHud& hud, const TutorialFlow& flow, int goal) {
    const std::string& text = GoalText(hud, flow.step, goal);
    if (!GoalIsCount(flow.step, goal))
        return text;
    const float target = GoalTarget(flow, flow.step, goal);
    char suffix[32]{};
    std::snprintf(suffix, sizeof(suffix), "　[%d/%d]", static_cast<int>(std::min(GoalValue(flow, goal), target)),
                  static_cast<int>(target));
    return text + suffix;
}

SpriteText::CapStyle KeyStyle() {
    SpriteText::CapStyle key{};
    key.boxed = false;
    key.textShare = 1.0f;
    key.gapShare = 0.0f;
    return key;
}

// 1 行を真ん中に揃えて描く。先に字の影、上に文。
void DrawLine(SpriteFont& font, const TutorialHud& hud, const std::string& text, float top, float alpha) {
    if (alpha <= 0.0f)
        return;
    SpriteText::CapStyle key = KeyStyle();
    const float width = SpriteText::MeasureRich(font, text, hud.textSize, key);
    const float left = hud.centerX - 0.5f * width;
    if (hud.shadowOffset > 0.0f) {
        key.text = Faded(hud.shadowColor, alpha);
        SpriteText::DrawRich(font, text, left + hud.shadowOffset, top + hud.shadowOffset, hud.textSize,
                             Faded(hud.shadowColor, alpha), key);
    }
    key.text = Faded(hud.keyColor, alpha);
    SpriteText::DrawRich(font, text, left, top, hud.textSize, Faded(hud.textColor, alpha), key);
}

// 行の並び（上から）。lines[i] の濃さは alphas[i]。後ろに縁のぼけた影を敷き、下端を bottomY に揃える。
void DrawBlock(SpriteFont& font, const TutorialHud& hud, const std::string* lines, const float* alphas, int count,
               float alpha) {
    if (alpha <= 0.0f || count <= 0)
        return;
    const float height = static_cast<float>(count) * hud.textSize + static_cast<float>(count - 1) * hud.lineGap;
    float top = hud.bottomY - height;
    float widest = 0.0f;
    for (int i = 0; i < count; ++i)
        widest = std::max(widest, SpriteText::MeasureRich(font, lines[i], hud.textSize, KeyStyle()));
    const float backWidth = widest * hud.backWidthScale;
    const float backHeight = height * hud.backHeightScale;
    SpriteText::Soft(font, hud.centerX - 0.5f * backWidth, top + 0.5f * (height - backHeight), backWidth, backHeight,
                     Faded(hud.backColor, alpha));
    for (int i = 0; i < count; ++i) {
        DrawLine(font, hud, lines[i], top, alpha * alphas[i]);
        top += hud.textSize + hud.lineGap;
    }
}

// 課題の途中：目標を 1〜2 行。現れる時は薄く始まり、できた行は薄くなり、次へ移る前に全体が消えていく。
void DrawStep(SpriteFont& font, const TutorialHud& hud, const TutorialFlow& flow) {
    const int goals = std::min(GoalCount(flow.step), kMaxLines);
    float alpha = Ramp(flow.stepTime, hud.fadeInSeconds);
    if (flow.clearTime >= 0.0f) {
        const float half = 0.5f * flow.clearSeconds;
        alpha *= 1.0f - Ramp(flow.clearTime - half, half);
    }
    std::string lines[kMaxLines];
    float alphas[kMaxLines]{};
    for (int goal = 0; goal < goals; ++goal) {
        lines[goal] = LineText(hud, flow, goal);
        alphas[goal] = GoalFraction(flow, goal) >= 1.0f ? hud.doneDim : 1.0f;
    }
    DrawBlock(font, hud, lines, alphas, goals, alpha);
}

// 全部終わった後：終わりの文を現し、しばらくして消す。
void DrawDone(SpriteFont& font, const TutorialHud& hud, const TutorialFlow& flow) {
    if (flow.doneTime >= hud.doneSeconds)
        return;
    const float alpha =
        Ramp(flow.doneTime, hud.fadeInSeconds) * Ramp(hud.doneSeconds - flow.doneTime, hud.fadeOutSeconds);
    const float full = 1.0f;
    DrawBlock(font, hud, &hud.doneText, &full, 1, alpha);
}

} // namespace

void TutorialHudSystem::LateUpdate(HIKARI::WorldView&, const HIKARI::FrameContext& frame) {
    if (!GameSession::IsPlaying(frame))
        return;
    ComponentLookup::ForEachGame<TutorialHud>([&](HIKARI::ObjectView object, TutorialHud& hud) {
        const TutorialFlow* flow = ComponentLookup::GameOnObject<TutorialFlow>(object);
        SpriteFont* font = ComponentLookup::GameOnObject<SpriteFont>(object);
        if (flow == nullptr || font == nullptr || !flow->started)
            return;
        if (flow->step < kStepCount)
            DrawStep(*font, hud, *flow);
        else
            DrawDone(*font, hud, *flow);
    });
}

} // namespace Project_TD2_2
