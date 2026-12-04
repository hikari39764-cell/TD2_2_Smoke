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

HIKARI::Color Faded(HIKARI::Color color, float alpha) {
    color.a *= alpha;
    return color;
}

const std::string& StepTitle(const TutorialHud& hud, int step) {
    switch (step) {
    case kStepWalk: return hud.walkTitle;
    case kStepLock: return hud.lockTitle;
    case kStepGourd: return hud.gourdTitle;
    case kStepRoll: return hud.rollTitle;
    default: return hud.healTitle;
    }
}

const std::string& GoalText(const TutorialHud& hud, int step, int goal) {
    switch (step) {
    case kStepWalk: return goal == 0 ? hud.walkGoal : hud.lookGoal;
    case kStepLock: return hud.lockGoal;
    case kStepGourd: return goal == 0 ? hud.shotGoal : hud.absorbGoal;
    case kStepRoll: return hud.rollGoal;
    default: return hud.healGoal;
    }
}

std::string Counted(const std::string& text, float value, float target) {
    char suffix[32]{};
    std::snprintf(suffix, sizeof(suffix), " %d/%d", static_cast<int>(std::min(value, target)),
                  static_cast<int>(target));
    return text + suffix;
}

SpriteText::CapStyle Caps(const TutorialHud& hud, float alpha) {
    SpriteText::CapStyle cap{};
    cap.fill = Faded(hud.capFillColor, alpha);
    cap.edge = Faded(hud.capEdgeColor, alpha);
    cap.text = Faded(hud.textColor, alpha);
    return cap;
}

float GoalBlockHeight(const TutorialHud& hud) {
    const float bar = hud.barHeight > 0.0f ? 0.4f * hud.lineGap + hud.barHeight : 0.0f;
    return hud.goalSize * 1.25f + bar + hud.lineGap;
}

// 課題の途中：見出し・課題の名前・目標（と進みの帯）。
void DrawStep(SpriteFont& font, const TutorialHud& hud, const TutorialFlow& flow) {
    const int goals = GoalCount(flow.step);
    const float left = hud.panelX + hud.padding;
    const float right = hud.panelX + hud.panelWidth - hud.padding;
    const float height = 2.0f * hud.padding + hud.headerSize + hud.lineGap + hud.titleSize + hud.lineGap +
                         static_cast<float>(goals) * GoalBlockHeight(hud) - hud.lineGap;
    SpriteText::Box(font, hud.panelX, hud.panelY, hud.panelWidth, height, hud.panelColor);

    float y = hud.panelY + hud.padding;
    char counter[16]{};
    std::snprintf(counter, sizeof(counter), " %d/%d", flow.step + 1, kStepCount);
    SpriteText::Draw(font, hud.headerText + counter, left, y, hud.headerSize, hud.headerColor);
    y += hud.headerSize + hud.lineGap;
    SpriteText::Draw(font, StepTitle(hud, flow.step), left, y, hud.titleSize, hud.textColor);
    if (flow.clearTime >= 0.0f) {
        const float width = SpriteText::Measure(font, hud.clearText, hud.titleSize);
        SpriteText::Draw(font, hud.clearText, right - width, y, hud.titleSize, hud.doneColor);
    }
    y += hud.titleSize + hud.lineGap;

    const SpriteText::CapStyle cap = Caps(hud, 1.0f);
    for (int goal = 0; goal < goals; ++goal) {
        const float fraction = GoalFraction(flow, goal);
        const bool done = fraction >= 1.0f;
        const std::string& text = GoalText(hud, flow.step, goal);
        const std::string line = GoalIsCount(flow.step, goal)
                                     ? Counted(text, GoalValue(flow, goal), GoalTarget(flow, flow.step, goal))
                                     : text;
        // 札の高さの分だけ、字を少し下げる（札が上の行に重ならないように）。
        const float lineTop = y + 0.125f * hud.goalSize;
        SpriteText::DrawRich(font, line, left, lineTop, hud.goalSize, done ? hud.doneColor : hud.textColor, cap);
        y += hud.goalSize * 1.25f;
        if (hud.barHeight > 0.0f) {
            y += 0.4f * hud.lineGap;
            const float width = right - left;
            SpriteText::Box(font, left, y, width, hud.barHeight, hud.barBackColor);
            SpriteText::Box(font, left, y, width * fraction, hud.barHeight, done ? hud.doneColor : hud.barColor);
            y += hud.barHeight;
        }
        y += hud.lineGap;
    }
}

// 全部終わった後：完了の文を出し、終わりに薄れて消える。
void DrawDone(SpriteFont& font, const TutorialHud& hud, const TutorialFlow& flow) {
    if (flow.doneTime >= hud.doneSeconds)
        return;
    const float remaining = hud.doneSeconds - flow.doneTime;
    const float alpha = hud.fadeSeconds > 0.0f ? std::clamp(remaining / hud.fadeSeconds, 0.0f, 1.0f) : 1.0f;
    const float left = hud.panelX + hud.padding;
    const float height = 2.0f * hud.padding + hud.titleSize + hud.lineGap + hud.goalSize * 1.25f;
    SpriteText::Box(font, hud.panelX, hud.panelY, hud.panelWidth, height, Faded(hud.panelColor, alpha));
    float y = hud.panelY + hud.padding;
    SpriteText::Draw(font, hud.doneTitle, left, y, hud.titleSize, Faded(hud.doneColor, alpha));
    y += hud.titleSize + hud.lineGap;
    SpriteText::DrawRich(font, hud.doneText, left, y + 0.125f * hud.goalSize, hud.goalSize, Faded(hud.textColor, alpha),
                         Caps(hud, alpha));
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
