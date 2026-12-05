#include "TitleScreen.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

#include "HIKARI/Extend/World.h"
#include "HIKARI/Project/ActionViews.h"
#include "HIKARI/Game/Ui.h"
#include "../Common/GameLog.h"
#include "../Ui/SpriteFont.h"
#include "../Ui/SpriteText.h"

namespace Project_TD2_2 {
namespace {

constexpr float kScreenWidth = 1920.0f;
constexpr float kScreenHeight = 1080.0f;
constexpr int kButtonCount = 2;
constexpr int kStartButton = 0;
constexpr int kQuitButton = 1;
// UI の入力（ProjectSettings/Input/ui.inputmap.json）。始めは切れているので、この画面の間だけ入れる。
constexpr std::string_view kUiContext = "UI";
constexpr std::string_view kNavigateAction = "UI.Navigate";
constexpr std::string_view kSubmitAction = "UI.Submit";
// 上下の倒しを 1 回と数える深さ（倒しきりを 1）と、戻ったと見る深さ。
constexpr float kNavigatePress = 0.5f;
constexpr float kNavigateRelease = 0.3f;

HIKARI::Color Faded(HIKARI::Color color, float alpha) {
    color.a *= alpha;
    return color;
}

float Ramp(float time, float seconds) { return seconds > 0.0f ? std::clamp(time / seconds, 0.0f, 1.0f) : 1.0f; }

// UTF-8 の 1 字の長さ（先頭のバイトから）。
size_t CharLength(uint8_t lead) {
    if (lead >= 0xF0u)
        return 4;
    if (lead >= 0xE0u)
        return 3;
    if (lead >= 0xC0u)
        return 2;
    return 1;
}

// 字の間に spacing (px) を足して並べる。draw が false なら幅だけ量る。並べた幅を返す。
float Spaced(SpriteFont& font, std::string_view text, float x, float y, float size, float spacing, HIKARI::Color color,
             bool draw) {
    float advance = 0.0f;
    bool first = true;
    while (!text.empty()) {
        const size_t length = std::min(CharLength(static_cast<uint8_t>(text[0])), text.size());
        const std::string_view one = text.substr(0, length);
        text.remove_prefix(length);
        if (!first)
            advance += spacing;
        first = false;
        advance +=
            draw ? SpriteText::Draw(font, one, x + advance, y, size, color) : SpriteText::Measure(font, one, size);
    }
    return advance;
}

void DrawImage(const HIKARI::Texture& texture, float centerX, float centerY, float width, float height,
               HIKARI::Color color) {
    if (!texture.IsSet() || color.a <= 0.0f)
        return;
    HIKARI::Ui::ImageStyle style{};
    style.tint = color;
    (void)HIKARI::Ui::Image(texture, centerX - width * 0.5f, centerY - height * 0.5f, width, height, style);
}

const std::string& ButtonText(const TitleScreen& title, int button) {
    return button == kStartButton ? title.startText : title.quitText;
}

float ButtonCenterY(const TitleScreen& title, int button) {
    return title.buttonTopY + title.buttonGap * static_cast<float>(button);
}

// マウスの指す所（1920 × 1080 の論理ピクセル）。読めなければ false。
bool PointerAt(float& x, float& y) {
    HIKARI::GameProjectPointerState pointer{};
    if (!HIKARI::Extend::CurrentWorld().GetInput().GetPointerState(pointer) || pointer.valid == 0u)
        return false;
    x = pointer.normalizedX * kScreenWidth;
    y = pointer.normalizedY * kScreenHeight;
    return true;
}

// 画面いっぱいに塗る。窓の縦横比が 16:9 でない時も隙間が出ないよう、論理の画面より外まで塗る。
void Cover(SpriteFont& font, HIKARI::Color color) {
    SpriteText::Box(font, -kScreenWidth, -kScreenHeight, kScreenWidth * 3.0f, kScreenHeight * 3.0f, color);
}

void SetUiInput(bool active) { HIKARI::Input::SetContext(kUiContext, active); }

} // namespace

void TitleScreen::OnStart() {
    selected = kStartButton;
    chosen = -1;
    time = 0.0f;
    leaveTime = 0.0f;
    navigateHeld = false;
    left = false;
    SetUiInput(true);
    GameLog::Info("Title", "Start");
}

void TitleScreen::OnDestroy() { SetUiInput(false); }

void TitleScreen::Update(float dt) {
    SpriteFont* font = Get<SpriteFont>();
    if (font == nullptr)
        return;
    time += dt;
    const float centerX = kScreenWidth * 0.5f;

    // 選ぶ・押す（押した後は受けない）。
    if (chosen < 0) {
        const float vertical = HIKARI::Input::Move(kNavigateAction).z;
        if (!navigateHeld && std::abs(vertical) >= kNavigatePress) {
            navigateHeld = true;
            // 上へ倒すと前のボタン、下へ倒すと次のボタン（端で回る）。
            selected = (selected + (vertical > 0.0f ? kButtonCount - 1 : 1)) % kButtonCount;
        } else if (navigateHeld && std::abs(vertical) <= kNavigateRelease) {
            navigateHeld = false;
        }
        float pointerX = 0.0f, pointerY = 0.0f;
        const bool hasPointer = PointerAt(pointerX, pointerY);
        for (int button = 0; button < kButtonCount; ++button) {
            const float boxLeft = centerX - buttonWidth * 0.5f;
            const float boxTop = ButtonCenterY(*this, button) - buttonHeight * 0.5f;
            if (hasPointer && pointerX >= boxLeft && pointerX <= boxLeft + buttonWidth && pointerY >= boxTop &&
                pointerY <= boxTop + buttonHeight)
                selected = button;
            // エンジンのボタンは押せる範囲にだけ使う（字は ttf ではなく、下で SpriteFont で描く）。
            if (HIKARI::Ui::Button("", boxLeft, boxTop, buttonWidth, buttonHeight))
                chosen = button;
        }
        if (chosen < 0 && HIKARI::Input::Pressed(kSubmitAction))
            chosen = selected;
        if (chosen >= 0) {
            selected = chosen;
            GameLog::InfoBounded<96>("Title", "Choose button=%s", chosen == kStartButton ? "Start" : "Quit");
        }
    } else {
        leaveTime += dt;
    }

    // 地と、真ん中のぼけた明るみ。
    Cover(*font, backColor);
    SpriteText::Soft(*font, centerX - kScreenWidth * 0.55f, kScreenHeight * 0.5f - kScreenHeight * 0.6f,
                     kScreenWidth * 1.1f, kScreenHeight * 1.2f, glowColor);

    // 題字：後ろに薄い漢字、手前に英字。
    DrawImage(kanjiImage, centerX, kanjiCenterY, kanjiHeight * kanjiAspect, kanjiHeight, kanjiColor);
    DrawImage(logoImage, centerX, logoCenterY, logoWidth, logoWidth / std::max(logoAspect, 0.01f), logoColor);

    // ボタンの字。選んでいるボタンには、後ろに縁のぼけた影を敷く。
    const float spacing = textSize * letterSpacing;
    for (int button = 0; button < kButtonCount; ++button) {
        const std::string& text = ButtonText(*this, button);
        const float width = Spaced(*font, text, 0.0f, 0.0f, textSize, spacing, {}, false);
        const float middle = ButtonCenterY(*this, button);
        const bool isSelected = button == selected;
        if (isSelected && selectedBackColor.a > 0.0f) {
            const float backWidth = width * selectedBackWidth, backHeight = textSize * selectedBackHeight;
            SpriteText::Soft(*font, centerX - backWidth * 0.5f, middle - backHeight * 0.5f, backWidth, backHeight,
                             selectedBackColor);
        }
        Spaced(*font, text, centerX - width * 0.5f, middle - textSize * 0.5f, textSize, spacing,
               isSelected ? selectedColor : textColor, true);
    }

    // 黒から現れ、押した後は黒くなっていく。黒くなりきったら移る。
    const float fadeIn = 1.0f - Ramp(time, fadeInSeconds);
    const float fadeOut = chosen >= 0 ? Ramp(leaveTime, fadeOutSeconds) : 0.0f;
    const float black = std::max(fadeIn, fadeOut);
    if (black > 0.0f)
        Cover(*font, HIKARI::Color{0.0f, 0.0f, 0.0f, black});
    if (chosen < 0 || left || fadeOut < 1.0f)
        return;
    left = true;
    SetUiInput(false);
    if (chosen == kQuitButton) {
        GameLog::Info("Title", "Quit");
        HIKARI::Scene::Quit();
        return;
    }
    if (!startScene.IsSet()) {
        GameLog::Warn("Title", "[TitleScreen] はじめるで移る場面が空です");
        return;
    }
    GameLog::InfoBounded<96>("Title", "Load scene=%s", startScene.guid);
    HIKARI::Scene::Load(std::string_view(startScene.guid));
}

} // namespace Project_TD2_2
