#include "RetryMenu.h"

#include <algorithm>
#include <cmath>
#include <string_view>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Game/Ui.h"
#include "HIKARI/Project/ActionViews.h"
#include "../Common/GameLog.h"
#include "BattleClock.h"
#include "../Ui/SpriteFont.h"
#include "../Ui/SpriteText.h"

namespace Project_TD2_2 {
namespace {

constexpr float kScreenWidth = 1920.0f;
constexpr float kScreenHeight = 1080.0f;
constexpr std::string_view kUiContext = "UI";
constexpr float kNavigatePress = 0.5f;
constexpr float kNavigateRelease = 0.3f;
// 選んでいる印（縦の棒）の太さと、字の大きさに対する高さ。
constexpr float kMarkWidth = 4.0f;
constexpr float kMarkHeightShare = 1.05f;

const char* ChoiceName(RetryChoice choice) {
    switch (choice) {
    case RetryChoice::Title: return "Title";
    case RetryChoice::Retry: return "Retry";
    case RetryChoice::Boss: return "Boss";
    case RetryChoice::StageTwo: return "StageTwo";
    case RetryChoice::StageThree: return "StageThree";
    case RetryChoice::None: break;
    }
    return "None";
}

const std::string& ChoiceText(const RetryMenu& menu, RetryChoice choice) {
    switch (choice) {
    case RetryChoice::Retry: return menu.retryText;
    case RetryChoice::Boss: return menu.bossText;
    case RetryChoice::StageTwo: return menu.stageTwoText;
    case RetryChoice::StageThree: return menu.stageThreeText;
    case RetryChoice::Title:
    case RetryChoice::None: break;
    }
    return menu.titleText;
}

// 勝った時は見出しとタイムの下から、負けた時は項目の並び全体を rowCenterY の真ん中に。
float RowY(const RetryMenu& menu, int row) {
    const float top = menu.won ? menu.winRowTopY
                               : menu.rowCenterY - menu.rowGap * 0.5f * static_cast<float>(std::max(menu.count - 1, 0));
    return top + menu.rowGap * static_cast<float>(row);
}

HIKARI::Color Faded(HIKARI::Color color, float alpha) {
    color.a *= alpha;
    return color;
}

void Centered(SpriteFont& font, std::string_view text, float x, float middle, float size, HIKARI::Color color) {
    SpriteText::Draw(font, text, x - SpriteText::Measure(font, text, size) * 0.5f, middle - size * 0.5f, size, color);
}

// 名前とタイムを 1 行に、全体が真ん中に来るよう並べる（名前は項目の字の色、タイムは color）。
void TimeRow(SpriteFont& font, std::string_view label, float seconds, float gap, float x, float middle, float size,
             HIKARI::Color labelColor, HIKARI::Color color) {
    const std::string time = BattleClock::Format(seconds);
    const float labelWidth = SpriteText::Measure(font, label, size);
    const float left = x - (labelWidth + gap + SpriteText::Measure(font, time, size)) * 0.5f;
    const float top = middle - size * 0.5f;
    SpriteText::Draw(font, label, left, top, size, labelColor);
    SpriteText::Draw(font, time, left + labelWidth + gap, top, size, color);
}

void Show(RetryMenu& menu) {
    // 初めに選んでおくのは、いちばん近い所からのやり直し（一番下の項目）。
    menu.selected = menu.count - 1;
    menu.shown = true;
    menu.shownSeconds = 0.0f;
    menu.navigateHeld = true; // 出た時に倒していた向きは数えない。
    HIKARI::Input::SetContext(kUiContext, true);
}

void Hide(RetryMenu& menu) {
    if (!menu.shown)
        return;
    menu.shown = false;
    HIKARI::Input::SetContext(kUiContext, false);
}

// 上下で選び、決定かマウスで押す。押した項目を返す（まだなら -1）。
int Control(RetryMenu& menu) {
    const float vertical = HIKARI::Input::Move("UI.Navigate").z;
    if (!menu.navigateHeld && std::abs(vertical) >= kNavigatePress) {
        menu.navigateHeld = true;
        menu.selected = (menu.selected + (vertical > 0.0f ? menu.count - 1 : 1)) % menu.count;
    } else if (menu.navigateHeld && std::abs(vertical) <= kNavigateRelease) {
        menu.navigateHeld = false;
    }
    HIKARI::GameProjectPointerState pointer{};
    const bool hasPointer =
        HIKARI::Extend::CurrentWorld().GetInput().GetPointerState(pointer) && pointer.valid != 0u;
    const float pointerX = pointer.normalizedX * kScreenWidth;
    const float pointerY = pointer.normalizedY * kScreenHeight;
    const float left = menu.centerX - menu.rowWidth * 0.5f;
    int pressed = -1;
    for (int row = 0; row < menu.count; ++row) {
        const float top = RowY(menu, row) - menu.rowGap * 0.5f;
        if (hasPointer && pointerX >= left && pointerX <= left + menu.rowWidth && pointerY >= top &&
            pointerY < top + menu.rowGap)
            menu.selected = row;
        if (HIKARI::Ui::Button("", left, top, menu.rowWidth, menu.rowGap))
            pressed = row;
    }
    if (pressed < 0 && HIKARI::Input::Pressed("UI.Submit"))
        pressed = menu.selected;
    return pressed;
}

void Draw(const RetryMenu& menu, SpriteFont& font) {
    const float alpha = menu.appearSeconds > 0.0f ? std::clamp(menu.shownSeconds / menu.appearSeconds, 0.0f, 1.0f)
                                                  : 1.0f;
    // 窓の縦横比が 16:9 でない時も隙間が出ないよう、論理の画面より外まで塗る。負け・勝ちの画面の色も、出ている間は
    // ここで（選びの字と同じ立即式の並びの中で）塗る。Flow の重ね順の決まった矩形は、立即式の画像の一部より上に
    // 来て、選びの字を覆ってしまうため。
    SpriteText::Box(font, -kScreenWidth, -kScreenHeight, kScreenWidth * 3.0f, kScreenHeight * 3.0f, menu.backdrop);
    SpriteText::Box(font, -kScreenWidth, -kScreenHeight, kScreenWidth * 3.0f, kScreenHeight * 3.0f,
                    Faded(menu.won ? menu.winShadeColor : menu.shadeColor, alpha));
    if (menu.won) {
        Centered(font, menu.winHeadingText, menu.centerX, menu.winHeadingY, menu.headingSize,
                 Faded(menu.winHeadingColor, alpha));
        TimeRow(font, menu.timeLabelText, menu.clearSeconds, menu.labelGap, menu.centerX, menu.winTimeY,
                menu.winTimeSize, Faded(menu.textColor, alpha), Faded(menu.timeColor, alpha));
    }
    for (int row = 0; row < menu.count; ++row) {
        const float middle = RowY(menu, row);
        const bool selected = row == menu.selected;
        const std::string& text = ChoiceText(menu, menu.options[static_cast<size_t>(row)]);
        Centered(font, text, menu.centerX, middle, menu.textSize,
                 Faded(selected ? menu.selectedColor : menu.textColor, alpha));
        if (!selected)
            continue;
        const float width = SpriteText::Measure(font, text, menu.textSize);
        const float height = menu.textSize * kMarkHeightShare;
        SpriteText::Box(font, menu.centerX - width * 0.5f - menu.markGap - kMarkWidth, middle - height * 0.5f,
                        kMarkWidth, height, Faded(menu.markColor, alpha));
    }
}

template <typename Visit>
void ForEachMenu(Visit&& visit) {
    HIKARI::ForEach<RetryMenu>([&](HIKARI::Entity, RetryMenu& menu) { visit(menu); });
}

} // namespace

void RetryMenu::OnStart() {
    shown = false;
    won = false;
    clearSeconds = 0.0f;
    count = 0;
    selected = 0;
    navigateHeld = false;
    shownSeconds = 0.0f;
    chosen = RetryChoice::None;
}

void RetryMenu::OnDestroy() { Hide(*this); }

namespace RetryMenuRules {

bool Present() {
    bool present = false;
    ForEachMenu([&](RetryMenu&) { present = true; });
    return present;
}

void Offer(bool beforeBoss, int stage, HIKARI::Color backdrop) {
    ForEachMenu([&](RetryMenu& menu) {
        if (menu.shown || menu.chosen != RetryChoice::None)
            return;
        menu.won = false;
        menu.backdrop = backdrop;
        menu.count = 0;
        menu.options[static_cast<size_t>(menu.count++)] = RetryChoice::Title;
        if (beforeBoss)
            menu.options[static_cast<size_t>(menu.count++)] = RetryChoice::Retry;
        menu.options[static_cast<size_t>(menu.count++)] = RetryChoice::Boss;
        if (!beforeBoss && stage >= 2)
            menu.options[static_cast<size_t>(menu.count++)] = RetryChoice::StageTwo;
        if (!beforeBoss && stage >= 3)
            menu.options[static_cast<size_t>(menu.count++)] = RetryChoice::StageThree;
        Show(menu);
        GameLog::InfoBounded<96>("Flow", "RetryOffer beforeBoss=%d stage=%d options=%d", beforeBoss ? 1 : 0, stage,
                                 menu.count);
    });
}

void OfferWin(float seconds, HIKARI::Color backdrop) {
    ForEachMenu([&](RetryMenu& menu) {
        if (menu.shown || menu.chosen != RetryChoice::None)
            return;
        menu.won = true;
        menu.backdrop = backdrop;
        menu.clearSeconds = seconds;
        menu.count = 0;
        menu.options[static_cast<size_t>(menu.count++)] = RetryChoice::Title;
        menu.options[static_cast<size_t>(menu.count++)] = RetryChoice::Boss;
        Show(menu);
        GameLog::InfoBounded<96>("Flow", "RetryOfferWin seconds=%.3f", static_cast<double>(seconds));
    });
}

RetryChoice Take() {
    RetryChoice taken = RetryChoice::None;
    ForEachMenu([&](RetryMenu& menu) {
        if (taken != RetryChoice::None || menu.chosen == RetryChoice::None)
            return;
        taken = menu.chosen;
        // 選んだ後は同じ場面で出し直さない（場面を読み直すまで chosen は残す）。
    });
    return taken;
}

bool Shown() {
    bool shown = false;
    ForEachMenu([&](RetryMenu& menu) { shown = shown || menu.shown; });
    return shown;
}

const HIKARI::SceneAsset* TitleScene() {
    const HIKARI::SceneAsset* scene = nullptr;
    ForEachMenu([&](RetryMenu& menu) {
        if (scene == nullptr && menu.titleScene.IsSet())
            scene = &menu.titleScene;
    });
    return scene;
}

} // namespace RetryMenuRules

namespace RetryMenuSystem {

void LateUpdate(float dt) {
    HIKARI::ForEach<RetryMenu>([&](HIKARI::Entity entity, RetryMenu& menu) {
        SpriteFont* font = entity.Get<SpriteFont>();
        if (!menu.shown || font == nullptr || menu.count <= 0)
            return;
        menu.shownSeconds += std::max(0.0f, dt);
        const int pressed = Control(menu);
        if (pressed >= 0) {
            menu.chosen = menu.options[static_cast<size_t>(pressed)];
            GameLog::InfoBounded<64>("Flow", "RetryChoose %s", ChoiceName(menu.chosen));
            Hide(menu);
            return;
        }
        Draw(menu, *font);
    });
}

} // namespace RetryMenuSystem

} // namespace Project_TD2_2
