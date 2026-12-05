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
// 始めの黒の間を数える時、1 フレームに数える時間の上限 (秒)。場面の読み込みで 1 フレームが長くなっても、
// 黒のまま待つ時間が一気に過ぎて、できかけの煙が見えないようにする。
constexpr float kMaxStepSeconds = 1.0f / 20.0f;
// 題字の後ろの明るみを描く楕円の枚数と、1 枚ごとに縮める割合（glowWidth・glowHeight に対して）。
constexpr int kGlowLayers = 5;
constexpr float kGlowShrink = 0.15f;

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

// 絵の横 u0..u1 の所を、真ん中 (centerX, centerY)・大きさ width × height で描く。rotation（ラジアン）で真ん中を軸に回す。
void DrawImage(const HIKARI::Texture& texture, float centerX, float centerY, float width, float height,
               HIKARI::Color color, float u0 = 0.0f, float u1 = 1.0f, float rotation = 0.0f) {
    if (!texture.IsSet() || color.a <= 0.0f || width <= 0.0f || height <= 0.0f)
        return;
    HIKARI::Ui::ImageStyle style{};
    style.tint = color;
    style.u0 = u0;
    style.u1 = u1;
    style.rotation = rotation;
    (void)HIKARI::Ui::Image(texture, centerX - width * 0.5f, centerY - height * 0.5f, width, height, style);
}

float ButtonTextX(const TitleScreen& title) { return title.buttonLeftX + title.markWidth + title.markGap; }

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
    time += std::min(dt, kMaxStepSeconds);

    // 選ぶ・押す（押した後と、始めに黒のまま待っている間は受けない）。
    const bool waiting = time < blackHoldSeconds;
    if (chosen < 0 && !waiting) {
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
            const float boxLeft = buttonLeftX;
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
    } else if (chosen >= 0) {
        leaveTime += dt;
    }

    // 地（a が 0 なら塗らず、後ろの 3D の場面を見せる）と、題字の後ろのぼけた明るみ。
    if (backColor.a > 0.0f)
        Cover(*font, backColor);
    // 楕円 1 枚では縁で明るさに段が出るので、大きさを少しずつ縮めた薄い楕円を重ねて、段を細かく散らす。
    if (glowColor.a > 0.0f) {
        const HIKARI::Color layer = Faded(glowColor, 1.0f / static_cast<float>(kGlowLayers));
        for (int i = 0; i < kGlowLayers; ++i) {
            const float scale = 1.0f - kGlowShrink * static_cast<float>(i);
            const float width = glowWidth * scale, height = glowHeight * scale;
            SpriteText::Soft(*font, glowCenterX - width * 0.5f, glowCenterY - height * 0.5f, width, height, layer);
        }
    }

    // 漢字の題字：一枚の絵を左右に分け、霧の下に咲を重ねる。霧の上には、画面の上から吊るす線。
    const float split = std::clamp(kanjiSplit, 0.0f, 1.0f);
    const float fullWidth = kanjiHeight * kanjiAspect;
    const float upperMiddle = kanjiTopY + kanjiHeight * 0.5f;
    const float lowerMiddle = upperMiddle + kanjiHeight + kanjiGap;
    if (threadWidth > 0.0f && threadColor.a > 0.0f) {
        // 窓が 16:9 より縦に長い時も切れて見えないよう、論理の画面の上より外から引く。
        const float threadBottom = kanjiTopY - threadGap;
        SpriteText::Box(*font, kanjiCenterX - threadWidth * 0.5f, -kScreenHeight, threadWidth,
                        std::max(0.0f, threadBottom + kScreenHeight), threadColor);
    }
    DrawImage(kanjiImage, kanjiCenterX, upperMiddle, fullWidth * split, kanjiHeight, kanjiColor, 0.0f, split);
    DrawImage(kanjiImage, kanjiCenterX, lowerMiddle, fullWidth * (1.0f - split), kanjiHeight, kanjiColor, split, 1.0f);

    // 英字の題字：真ん中を軸に回して縦向きにする。
    constexpr float kDegreesToRadians = 3.14159265f / 180.0f;
    DrawImage(logoImage, logoCenterX, logoCenterY, logoLength, logoLength / std::max(logoAspect, 0.01f), logoColor,
              0.0f, 1.0f, logoRotation * kDegreesToRadians);

    // ボタンの字（左揃え）。選んでいるボタンは明るい字にし、字の左に縦の棒を立てる。
    const float spacing = textSize * letterSpacing;
    for (int button = 0; button < kButtonCount; ++button) {
        const float middle = ButtonCenterY(*this, button);
        const bool isSelected = button == selected;
        if (isSelected && markWidth > 0.0f && markColor.a > 0.0f)
            SpriteText::Box(*font, buttonLeftX, middle - markHeight * 0.5f, markWidth, markHeight, markColor);
        Spaced(*font, ButtonText(*this, button), ButtonTextX(*this), middle - textSize * 0.5f, textSize, spacing,
               isSelected ? selectedColor : textColor, true);
    }

    // 始めは黒のまま待ってから黒から現れ、押した後は黒くなっていく。黒くなりきったら移る。
    const float fadeIn = waiting ? 1.0f : 1.0f - Ramp(time - blackHoldSeconds, fadeInSeconds);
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
