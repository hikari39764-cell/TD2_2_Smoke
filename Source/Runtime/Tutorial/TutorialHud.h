#pragma once

#include <string>

#include "HIKARI/Game.h"

namespace Project_TD2_2 {

// チュートリアルの画面の文。同じ物体の TutorialFlow の課題を、同じ物体の SpriteFont で左上の板に描く。
// 文の中の [ ] で囲んだ所はボタンの札になる（[WASD] など）。
struct TutorialHud : HIKARI::Component {
    HIKARI_COMPONENT(TutorialHud, "チュートリアルの画面")
    NOTE("同じ物体の「チュートリアルの流れ」と「スプライトフォント」を使います。文の [ ] で囲んだ所はボタンの札に"
         "なります。文に新しい字を使う時は、スプライトフォントの png を作り直してください（字が無いと描かれません）。")
    FIELD(std::string, headerText, "チュートリアル", "見出し（後ろに「 1/5」が付く）", HIKARI::Group("文"))
    FIELD(std::string, walkTitle, "歩く・見回す", "課題 1 の名前")
    FIELD(std::string, walkGoal, "[WASD]/[左スティック] で歩こう", "課題 1：歩く")
    FIELD(std::string, lookGoal, "[マウス]/[右スティック] で周りを見回そう", "課題 1：見回す")
    FIELD(std::string, lockTitle, "ロックオン", "課題 2 の名前")
    FIELD(std::string, lockGoal, "[Tab]/[R3] でカカシにロックオンしよう", "課題 2：ロックオン")
    FIELD(std::string, gourdTitle, "ひょうたん", "課題 3 の名前")
    FIELD(std::string, shotGoal, "[左クリック]/[RT] で煙を撃ち、カカシに当てよう", "課題 3：撃つ（後ろに数が付く）")
    FIELD(std::string, absorbGoal, "[右クリック]/[LT] を長押しして煙を吸おう", "課題 3：吸う")
    FIELD(std::string, rollTitle, "回避", "課題 4 の名前")
    FIELD(std::string, rollGoal, "[Space]/[B] で回避しよう", "課題 4：回避（後ろに数が付く）")
    FIELD(std::string, healTitle, "回復", "課題 5 の名前")
    FIELD(std::string, healGoal, "体力が減った。[R]/[X] で回復しよう", "課題 5：回復")
    FIELD(std::string, clearText, "できた！", "課題ができた時")
    FIELD(std::string, doneTitle, "チュートリアル完了", "全部終わった時の名前")
    FIELD(std::string, doneText, "橋の先の壁が開いた。ボスのもとへ向かおう", "全部終わった時の文")

    FIELD(float, panelX, 56.0f, "板の左 (px。画面は 1920 × 1080)", HIKARI::Range(0.0f, 1920.0f), HIKARI::Step(1.0f),
          HIKARI::Group("置き方"))
    FIELD(float, panelY, 56.0f, "板の上 (px)", HIKARI::Range(0.0f, 1080.0f), HIKARI::Step(1.0f))
    FIELD(float, panelWidth, 820.0f, "板の幅 (px)", HIKARI::Range(100.0f, 1920.0f), HIKARI::Step(1.0f))
    FIELD(float, padding, 22.0f, "板の内側の余白 (px)", HIKARI::Range(0.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(float, headerSize, 24.0f, "見出しの字の大きさ (px)", HIKARI::Range(8.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(float, titleSize, 40.0f, "課題の名前の字の大きさ (px)", HIKARI::Range(8.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(float, goalSize, 28.0f, "目標の字の大きさ (px)", HIKARI::Range(8.0f, 200.0f), HIKARI::Step(1.0f))
    FIELD(float, lineGap, 14.0f, "行の間 (px)", HIKARI::Range(0.0f, 100.0f), HIKARI::Step(1.0f))
    FIELD(float, barHeight, 6.0f, "目標の進みの帯の太さ (px、0 で出さない)", HIKARI::Range(0.0f, 50.0f),
          HIKARI::Step(1.0f))
    FIELD(float, doneSeconds, 6.0f, "全部終わった時の文を出しておく時間 (秒)", HIKARI::Range(0.0f, 60.0f),
          HIKARI::Step(0.1f))
    FIELD(float, fadeSeconds, 0.6f, "全部終わった時の文が消えていく時間 (秒)", HIKARI::Range(0.0f, 10.0f),
          HIKARI::Step(0.1f))

    FIELD(HIKARI::Color, panelColor, (HIKARI::Color{0.02f, 0.03f, 0.05f, 0.6f}), "板の色", HIKARI::Group("色"))
    FIELD(HIKARI::Color, headerColor, (HIKARI::Color{0.72f, 0.77f, 0.83f, 1.0f}), "見出しの色")
    FIELD(HIKARI::Color, textColor, (HIKARI::Color{1.0f, 1.0f, 1.0f, 1.0f}), "文の色")
    FIELD(HIKARI::Color, doneColor, (HIKARI::Color{0.62f, 0.95f, 0.56f, 1.0f}), "できた目標と「できた！」の色")
    FIELD(HIKARI::Color, barBackColor, (HIKARI::Color{1.0f, 1.0f, 1.0f, 0.18f}), "進みの帯の底の色")
    FIELD(HIKARI::Color, barColor, (HIKARI::Color{0.98f, 0.84f, 0.42f, 1.0f}), "進みの帯の色")
    FIELD(HIKARI::Color, capFillColor, (HIKARI::Color{0.12f, 0.13f, 0.16f, 0.95f}), "ボタンの札の地の色")
    FIELD(HIKARI::Color, capEdgeColor, (HIKARI::Color{0.85f, 0.87f, 0.9f, 1.0f}), "ボタンの札の縁の色")
};

} // namespace Project_TD2_2
