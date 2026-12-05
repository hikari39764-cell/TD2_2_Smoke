#pragma once

#include <string>

#include "HIKARI/Game.h"

namespace Project_TD2_2 {

// タイトル画面。暗い地に、大きく薄い漢字の題字（霧咲）を敷き、その手前に英字の題字（KIRISAKI）、その下にボタン
// （はじめる・やめる）を出す。ボタンはエンジンの Ui::Button を押せる範囲に使い、字は同じ物体の SpriteFont で描く。
// マウスで押すほか、ゲームパッド・キーボード（UI の入力：上下で選び、決定で押す）でも選べる。
struct TitleScreen : HIKARI::Component {
    HIKARI_COMPONENT(TitleScreen, "タイトル画面")
    NOTE("同じ物体の「スプライトフォント」でボタンの字を描きます。ボタンの文を変えて新しい字が要る時は、"
         "Tools/SpriteFont/TitleFont.chars.txt に字を足してツールを流し直してください（字が無いと描かれません）。"
         "画面は 1920 × 1080 の論理ピクセルで置きます。")
    FIELD(HIKARI::Texture, kanjiImage, {}, "後ろに薄く敷く漢字の題字（霧咲）", HIKARI::Group("題字"))
    FIELD(float, kanjiHeight, 760.0f, "漢字の題字の高さ (px)", HIKARI::Range(10.0f, 2000.0f), HIKARI::Step(1.0f))
    FIELD(float, kanjiAspect, 2.115f, "漢字の題字の絵の 横 ÷ 縦（絵を替えたら合わせる。今の絵は 495 × 234）",
          HIKARI::Range(0.05f, 20.0f), HIKARI::Step(0.001f))
    FIELD(float, kanjiCenterY, 470.0f, "漢字の題字の真ん中の縦の位置 (px)", HIKARI::Range(0.0f, 1080.0f),
          HIKARI::Step(1.0f))
    FIELD(HIKARI::Color, kanjiColor, (HIKARI::Color{0.55f, 0.55f, 0.56f, 0.14f}), "漢字の題字の色（薄さは a）")
    FIELD(HIKARI::Texture, logoImage, {}, "手前の英字の題字（KIRISAKI）")
    FIELD(float, logoWidth, 900.0f, "英字の題字の幅 (px)", HIKARI::Range(10.0f, 1920.0f), HIKARI::Step(1.0f))
    FIELD(float, logoAspect, 6.281f, "英字の題字の絵の 横 ÷ 縦（絵を替えたら合わせる。今の絵は 1206 × 192）",
          HIKARI::Range(0.05f, 50.0f), HIKARI::Step(0.001f))
    FIELD(float, logoCenterY, 450.0f, "英字の題字の真ん中の縦の位置 (px)", HIKARI::Range(0.0f, 1080.0f),
          HIKARI::Step(1.0f))
    FIELD(HIKARI::Color, logoColor, (HIKARI::Color{0.93f, 0.91f, 0.86f, 1.0f}), "英字の題字の色")

    FIELD(std::string, startText, "はじめる", "はじめるボタンの文", HIKARI::Group("ボタン"))
    FIELD(std::string, quitText, "やめる", "やめるボタンの文")
    FIELD(HIKARI::SceneAsset, startScene, {}, "はじめるで移る場面")
    FIELD(float, buttonTopY, 720.0f, "一つ目のボタンの真ん中の縦の位置 (px)", HIKARI::Range(0.0f, 1080.0f),
          HIKARI::Step(1.0f))
    FIELD(float, buttonGap, 76.0f, "ボタンとボタンの間（真ん中から真ん中まで、px）", HIKARI::Range(0.0f, 500.0f),
          HIKARI::Step(1.0f))
    FIELD(float, textSize, 36.0f, "ボタンの字の大きさ (px)", HIKARI::Range(8.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(float, buttonWidth, 320.0f, "ボタンの押せる幅 (px)", HIKARI::Range(10.0f, 1920.0f), HIKARI::Step(1.0f))
    FIELD(float, buttonHeight, 60.0f, "ボタンの押せる高さ (px)", HIKARI::Range(10.0f, 500.0f), HIKARI::Step(1.0f))
    FIELD(float, letterSpacing, 0.3f, "字の間に足す空き（字の大きさに対する割合）", HIKARI::Range(0.0f, 2.0f),
          HIKARI::Step(0.05f))
    FIELD(HIKARI::Color, textColor, (HIKARI::Color{0.62f, 0.6f, 0.56f, 1.0f}), "選んでいないボタンの字の色")
    FIELD(HIKARI::Color, selectedColor, (HIKARI::Color{0.96f, 0.93f, 0.86f, 1.0f}), "選んでいるボタンの字の色")
    FIELD(HIKARI::Color, selectedBackColor, (HIKARI::Color{0.42f, 0.3f, 0.2f, 0.55f}),
          "選んでいるボタンの後ろの、縁のぼけた影の色")
    FIELD(float, selectedBackWidth, 1.9f, "…影の幅（文の幅に対する倍率）", HIKARI::Range(0.0f, 5.0f),
          HIKARI::Step(0.05f))
    FIELD(float, selectedBackHeight, 1.5f, "…影の高さ（字の大きさに対する倍率）", HIKARI::Range(0.0f, 5.0f),
          HIKARI::Step(0.05f))

    FIELD(HIKARI::Color, backColor, (HIKARI::Color{0.035f, 0.035f, 0.04f, 1.0f}), "画面の地の色",
          HIKARI::Group("地と間"))
    FIELD(HIKARI::Color, glowColor, (HIKARI::Color{0.16f, 0.16f, 0.17f, 0.5f}), "画面の真ん中の、ぼけた明るみの色")
    FIELD(float, fadeInSeconds, 1.2f, "始めに黒から現れる時間 (秒)", HIKARI::Range(0.0f, 10.0f), HIKARI::Step(0.1f))
    FIELD(float, fadeOutSeconds, 0.8f, "ボタンを押してから黒くなりきるまで (秒)", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.1f))

    void OnStart() override;
    void Update(float dt) override;
    void OnDestroy() override;

    // 動いている間の状態（保存しない）。
    int selected = 0;
    int chosen = -1;        // 押したボタン（-1 はまだ）
    float time = 0.0f;      // 現れてから
    float leaveTime = 0.0f; // 押してから
    bool navigateHeld = false;
    bool left = false;
};

} // namespace Project_TD2_2
